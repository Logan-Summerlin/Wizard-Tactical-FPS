# engine/net — networking foundation

`engine/net` (target `grim_net`, links `grim_core` and, privately, GameNetworkingSockets and ENet
1.3.18) moves game messages between a server and its clients. It is the base
for Spike C (Phase 0 gate) and the Phase 2 networked prototype. The decisions
behind it are [ADR-0007](../adr/ADR-0007-authoritative-server-netcode.md)
(authoritative server, snapshots, prediction) and
[ADR-0008](../adr/ADR-0008-transport-abstraction.md) (transport abstraction).
Plan references: [§3.6](../PROJECT_PLAN.md#36-network-budget),
[§5.3](../PROJECT_PLAN.md#53-executables-and-process-model),
[§8.1–8.3, 8.6, 8.10–8.11](../PROJECT_PLAN.md#8-networking), [§17](../PROJECT_PLAN.md#17-security-and-anti-cheat).

Everything is in namespace `grim`; include `engine/net/net.h` or the
individual headers. Runtime rules from
[architecture.md §4](architecture.md#4-code-conventions-adr-0001) apply: no
exceptions, no RTTI, no allocation in steady state (see §8).

```text
game/server, game/client
        │  opaque payloads (UserCmds, snapshots, reliable game messages)
        ▼
NetConnection        handshake, 16-bit sequences + acks, stale drop, keepalive,
  (connection.h)     timeout, clean disconnect, NetStats; ClockSync on the client
        │  datagrams on NetChannel::Unreliable / NetChannel::Reliable
        ▼
Transport            FakeNetConditions (optional decorator: lag, jitter, loss, dup)
  (transport.h)        └─ LoopbackTransport (in-process)  or  EnetTransport (UDP)
```

| Header | Contents |
|---|---|
| `net_types.h` | `NetAddress`, `PeerId`, `NetChannel`, disconnect reasons, `NetEvent`, `NetPeerStats`, `NetClock` / `ManualNetClock`, limits |
| `transport.h` | `Transport` interface (module seam) |
| `loopback_transport.h` | `LoopbackHub`, `LoopbackTransport` |
| `enet_transport.h` | `EnetTransport`, `EnetTransportConfig` |
| `fake_net.h` | `FakeNetConditions`, `FakeNetSettings`, cvars `net_fake*` |
| `connection.h` | `NetConnection`, `NetMessage`, `NetConnectionConfig`, `net_timeout` |
| `net_stats.h` | `NetStats`, `NetStatsTracker` |
| `clock_sync.h` | `ClockSync`, `ClockSyncConfig` |
| `net.h` | umbrella |

## 1. Basic types

* **`NetAddress`**: `kind` (`None`, `Loopback`, `Ipv4`), `ipv4` in host byte
  order (127.0.0.1 = `0x7F000001`), `port`. Constructors `loopback(n)`,
  `from_ipv4`, `from_octets`, `any(port)`, `localhost(port)`.
  `NetAddress::parse(text, &out, default_port)` accepts `loopback[:n]`,
  `localhost[:port]` and dotted IPv4 with an optional port, strictly (no host
  names; `EnetTransport::resolve` adds a blocking DNS lookup). `format` /
  `to_string` give `127.0.0.1:27500`, `loopback`, `loopback:3`.
* **`PeerId`** (`u32`, 0 invalid): one connection on one transport. It packs a
  slot index (low 12 bits) and a per-slot generation (high 20 bits), so it is
  stable for the life of the connection, a closed connection's id never
  matches a later one, and lookups are O(1) without hashing.
* **`NetChannel`**: `Unreliable` (may be lost; *sequenced*: a message older
  than one already delivered is dropped) and `Reliable` (never lost while
  connected, delivered in send order). No ordering between channels.
* **Limits**: `kNetMaxUnreliableSize` = 1,200 bytes (one datagram of payload,
  plan §3.6), `kNetMaxMessageSize` = 256 KiB per reliable message (larger game
  data, e.g. a big gamestate, must be split by the caller), `kNetMaxPeers` =
  4,095, `kNetDefaultPort` = 27500.
* **Disconnect reasons** (`u32`): `kNetDisconnectNone`, `Timeout`, `Closed`,
  `ProtocolMismatch`, `ServerFull`, `Rejected`, `Kicked`, `Shutdown`,
  `ProtocolError`, `Unreachable`; the game owns every value from
  `kNetDisconnectUser` (256) up. `net_disconnect_reason_name(r)`.
* **`NetClock`**: `now()` in seconds. `net_real_clock()` wraps
  `time_seconds()`; `ManualNetClock` (`set`, `advance`) makes conditioning,
  keepalives, timeouts and rates deterministic in tests and simulations.

## 2. Transport contract

```cpp
class Transport {                                   // ADR-0008 seam (virtual)
    Status listen(u16 port, u32 max_peers);         // server; port 0 = ephemeral
    Status connect(const NetAddress&, PeerId* out); // client, one connection at a time
    bool send(PeerId, NetChannel, const void* data, u32 size);
    void disconnect(PeerId, u32 reason);
    bool poll(NetEvent* out);                       // one event per call, never blocks
    void flush();                                   // push queued datagrams now
    void shutdown();                                // close everything; reusable afterwards
    bool peer_stats(PeerId, NetPeerStats*) const;   // rtt, loss, bytes/messages in/out, mtu
    bool peer_address(PeerId, NetAddress*) const;
    u32  peers(PeerId* out, u32 capacity) const;    // connected peers
    bool is_server() const; bool is_active() const; NetAddress local_address() const;
    void describe(char* out, usize cap) const;      // one line for net_status
};
```

Rules every implementation follows (tests check them on each):

1. Events are `Connected(peer, address)`, `Disconnected(peer, reason)` and
   `Received(peer, channel, data, size)`. **A Received event's data is valid
   until the next `poll()`** (or `shutdown()`) on the same transport.
2. A client's `connect()` returns the server's `PeerId` at once; `Connected`
   (or `Disconnected` with `ProtocolMismatch`, `ServerFull`, `Timeout`,
   `Shutdown`, ...) follows from `poll()`. On a client, **`Connected` means
   the server accepted us**; sending before it fails.
3. `send()` refuses (false, logged) empty messages, unreliable messages above
   1,200 bytes, reliable messages above 256 KiB, unknown peers and peers not
   yet connected.
4. `disconnect(peer, reason)` is graceful: what was already sent is still
   delivered, then the remote gets `Disconnected(reason)`. The local side gets
   **no** event for it and no further events from that peer.
5. Transports are single-threaded objects (one thread per transport).
   Different transports may live on different threads.

Typical frame (any transport):

```cpp
NetEvent ev;
while (transport.poll(&ev)) { route ev by ev.peer; }
... game logic sends ...
transport.flush();
```

### 2.1 LoopbackTransport

An in-process hub: `LoopbackHub hub; LoopbackTransport server(hub);
server.listen(0, 16); LoopbackTransport client(hub);
client.connect(NetAddress::loopback(), &peer);`. One endpoint per hub may
listen; any number of client endpoints connect to it. Used by the listen
server, offline play with bots, Spike C's single-process mode and
deterministic tests (plan §5.3: every mode runs the networked code path).

* Zero latency: a message sent now is returned by the receiver's next
  `poll()`. Delivery is one FIFO per endpoint, so order is preserved on both
  channels and even across them. Wrap an endpoint in `FakeNetConditions` for
  latency and loss.
* Queues are double-buffered byte arrays (`MemTag::Network`) that grow to the
  high-water mark and are then reused. If a receiver stops polling,
  unreliable messages are dropped above 4 MiB queued (like a full socket
  buffer) and reliable sends fail (logged) above 64 MiB.
* Connection requests and acceptances that are never processed (an endpoint
  shut down or destroyed meanwhile) are answered, so no side waits forever:
  clients of a server that goes away get `Disconnected(Shutdown)`; a server
  that accepted a client which already gave up gets `Disconnected(Closed)`.
* Remote addresses are `NetAddress::loopback(<endpoint number>)`.
* Destroy endpoints before their hub; endpoints that outlive it become inert.

### 2.2 EnetTransport

UDP through ENet (prototype for Phases 0–2; GameNetworkingSockets replaces it
before release, ADR-0008). `EnetTransportConfig`:

| Field | Default | Meaning |
|---|---|---|
| `protocol_id` | `0x47524D01` (`kEnetDefaultProtocolId`) | sent in ENet's connect data; the server refuses other values |
| `bind_address` | `any()` | server interface (`localhost()` in tests); the port comes from `listen()` |
| `timeout_ms` / `timeout_min_ms` | 10000 / 5000 | ENet peer timeout (max / min), see below |
| `ping_interval_ms` | 250 | ENet pings idle peers |
| `mtu` | 1232 (`kEnetDefaultMtu`) | datagram size: the IPv6 minimum MTU minus IP/UDP headers |
| `shutdown_linger_ms` | 100 | `shutdown()` waits at most this long for disconnect acknowledgements |

Mapping:

* **Channels**: ENet channel 0 = `Unreliable` (packet flags 0, ENet's
  unreliable *sequenced* mode), channel 1 = `Reliable`
  (`ENET_PACKET_FLAG_RELIABLE`; ENet fragments messages larger than a
  datagram). With a 1,232-byte MTU a 1,200-byte unreliable message always fits
  one datagram (ENet's fragment threshold is MTU − 28); larger unreliable
  messages are refused instead of being silently turned into reliable
  fragments. Received messages above the limits are dropped.
* **Handshake**: the client connects with `protocol_id` as connect data. On a
  mismatch the server disconnects the peer with `ProtocolMismatch` and never
  reports it. Otherwise the server reports `Connected` and sends an 8-byte
  accept (`"GACC"`, `protocol_id`) as the first reliable packet; the client
  reports `Connected` only when that accept arrives and drops unreliable
  packets that precede it.
* **Reasons** travel in ENet's disconnect data as `reason + 1`, because ENet
  itself reports 0 for timeouts and resets: received 0 = `Timeout`.
* **Disconnects** use `enet_peer_disconnect_later` (queued data first). A
  client host has two ENet peers, so it can reconnect immediately while the
  previous connection is still finishing its disconnect.
* **Timeouts**: ENet drops a peer whose reliable traffic (including its
  pings) stays unacknowledged for `timeout_ms` (or for `timeout_min_ms` once
  ENet's retry limit is reached): `Disconnected(Timeout)`. A connect attempt
  to a port nobody listens on ends the same way.
* **Shutdown**: flush, then (with linger) disconnect every peer after its
  queued data and service the host until all disconnects are acknowledged or
  the linger expires, then send an immediate disconnect notice to whatever is
  left. With `shutdown_linger_ms = 0` the notice is immediate; remotes still
  get `Disconnected(Shutdown)` but may lose reliable data sent in the same
  frame (ENet resets a peer's queues on disconnect). For a graceful server
  quit, disconnect the connections and keep polling for a few frames before
  `shutdown()`.
* `poll()` calls `enet_host_service(host, &event, 0)`: never blocks.
* Hardening: `maximumPacketSize` = 256 KiB and `maximumWaitingData` = 4 MiB
  per host (ENet's defaults are 32 MiB), so a hostile peer cannot make us
  buffer arbitrary amounts.
* `enet_initialize` / `enet_deinitialize` are reference-counted (mutex) across
  instances. `EnetTransport::resolve(text, default_port)` parses or looks a
  host name up (blocking; call it at connect time only).
* ENet allocates internally per packet and acknowledgement (C heap, not the
  tagged heap); accepted for the prototype transport.

### 2.3 FakeNetConditions (network conditioner)

A decorator usable in front of any transport, on client and server alike:

```cpp
EnetTransport udp;
FakeNetConditions net(udp);              // follows the net_fake* cvars
net.connect(address, &server);           // then use `net` exactly like `udp`
```

| Cvar | Range | Meaning |
|---|---|---|
| `net_fakelag` | 0–2000 ms | one-way delay added to outgoing messages (`net_fakelag 50` on both ends = +100 ms round trip, the Spike C setting) |
| `net_fakejitter` | 0–1000 ms | uniform ± variation of that delay |
| `net_fakeloss` | 0–100 % | unreliable messages dropped; reliable ones delayed as if retransmitted |
| `net_fakedup` | 0–100 % | unreliable messages duplicated (each copy its own delay) |
| `net_fakeincoming` | 0/1 | also condition received messages |

* Each process has its own cvars; a decorator follows them (read on every
  send/poll/flush) until `set_settings(FakeNetSettings)` switches it to
  explicit settings (tests); `use_cvars()` switches back.
* **Unreliable**: dropped with `loss_pct`, duplicated with `duplicate_pct`,
  delayed by `lag ± jitter`; jitter reorders them, and the sequencing layer
  above (NetConnection) drops the stale ones.
* **Reliable**: never dropped or reordered. Each emulated loss (probability
  `loss_pct`, at most 8 in a row) adds one retransmission delay
  (`reliable_retransmit_ms`, default `2 × lag + jitter`, at least 20 ms), and
  a reliable message is never released before an earlier one to the same peer
  (head-of-line blocking, as with a real retransmission). Not duplicated.
* `disconnect()` is queued after the messages still delayed for that peer, and
  the peer's later events are suppressed, so the Transport contract holds. A
  remote `Disconnected` is delivered after the delayed data of that peer.
* **Deterministic**: all randomness comes from a `grim::Rng` seeded in the
  constructor (`reseed()`); with a `ManualNetClock` the drop/delay/reorder
  pattern is identical on every run and platform. Timing precision is the
  caller's poll/flush rate (packets are released when due at the next
  `poll()`/`flush()`).
* `counters()` (sent, delayed, dropped, duplicated, reliable_retransmits),
  `queued_outgoing()`, `queued_incoming()`. `peer_stats()` passes through to
  the inner transport and describes the real link; NetConnection statistics
  include the fake conditions.

### 2.4 GnsTransport

The default `net_transport gns` uses encrypted direct IP, an address challenge and no certificate authority (ADR-0021). Select `enet` on both ends for private LAN tests. GNS services UDP on its own thread. Poll dispatches callbacks, drains messages and reports closure. Reliable traffic is ordered. Unreliable traffic uses no Nagle delay and drops older message numbers. ICE is disabled.

## 3. NetConnection

One connection's protocol state on top of a transport; game payloads stay
opaque bytes. A server keeps one `NetConnection` per peer (route events by
`PeerId`); a client has one. Objects are non-copyable and non-movable (they
are linked into the `net_status` registry): keep them in a `Pool` or a fixed
array.

```cpp
// client
transport.connect(address, &server);
connection.init_client(transport, server, config, "player");
// every frame
while (transport.poll(&ev)) if (connection.process(ev, &msg)) handle(msg);
if (connection.update(&msg)) handle(msg);          // keepalive, timeout, stats
connection.send_unreliable(cmd, size, &sequence);  // Connected state only
transport.flush();

// server
Connected event   -> connections[ev.peer].init_server(transport, ev.peer, ev.address, config)
other events      -> connections[ev.peer].process(ev, &msg)
ClientHello msg   -> accept(client_id, tick_rate, server_info) or reject(reason, text)
Disconnected msg  -> free the slot
```

`NetMessage.type`: `ClientHello` (server; `text` = client name), `Connected`
(client; `text` = server info, `welcome()` has id and tick rate), `Rejected`
(client; `reason`, `text`), `Unreliable` (`sequence`, `data`, `size`),
`Reliable` (`data`, `size`), `Disconnected` (`reason`, `text`). Payload
pointers are valid until the next transport `poll()`.

**States**: `Disconnected` → client: `Connecting` (transport) → `Handshaking`
(Hello sent) → `Connected`; server: `Handshaking` (waiting for Hello) →
`PendingAccept` (the application decides) → `Connected`.

`NetConnectionConfig`: `protocol_version` (must match), `timeout_seconds`
(0 = cvar `net_timeout`, default 10 s, read every update), `keepalive_seconds`
(0.25: an empty unreliable packet after that much send silence),
`initial_sequence`, `clock`.

### 3.1 Handshake

1. Client → server, reliable: `Hello{magic "GRIM", protocol_version, client_name, connect_data}`.
2. Server: wrong magic → `Reject(ProtocolMismatch, "not a Grimoire client")`;
   different `protocol_version` → `Reject(ProtocolMismatch, "protocol version
   mismatch (server X, client Y)")`, both automatic; otherwise the
   application gets `ClientHello` and calls `accept()` (sends
   `Welcome{magic, version, client_id, tick_rate, server_info}`) or
   `reject(reason, text)`.
3. After `Reject` the server closes the transport peer with the same reason.

Names, server info and reason texts are length-checked and control
characters are replaced with `?` (no console or log injection). A client that
is never accepted, or a peer that never says Hello, times out.

### 3.2 Unreliable sequencing and acknowledgements

Every unreliable packet carries its 16-bit sequence number, the newest
sequence delivered from the peer (`ack`), 32 `ack bits` (bit *i*: `ack − 1 − i`
delivered) and the time that newest packet waited before this one was sent
(ack delay, ¼ ms units). Sequence order is modulo 2¹⁶
(`net_sequence_newer(a, b)`: `a` is within 32,767 steps after `b`), so
wraparound at 65,535 is seamless.

* **Stale drop**: a packet not newer than the newest delivered one (reordered
  or duplicated) is dropped (`stats().stale_dropped`) and **never
  acknowledged**, so "acked" always means "delivered to the peer's
  application" — what delta compression against the last acknowledged
  snapshot needs (ADR-0007).
* **Delivery notification**: `set_delivery_callback(fn, user)` reports every
  sent packet once: `delivered = true` when acknowledged, `false` when it
  leaves the 33-packet ack window unacknowledged (or 256 newer packets were
  sent without any ack). `ack_state(sequence)` answers `Unknown`, `Pending`,
  `Acked` or `Lost` for the last 256 packets; `is_acked(sequence)`.
* An ack for a sequence never sent is ignored (counted as malformed).
* Keepalives are empty unreliable packets: they carry acks and RTT samples and
  are never delivered to the application (so empty payloads cannot be sent).

### 3.3 Reliable messages, keepalive, timeout, disconnect

* `send_reliable()` passes through the transport's reliable channel with a
  1-byte type prefix (payload ≤ 256 KiB − 1).
* `update()` sends keepalives and closes the connection when nothing valid
  arrived for the timeout: `Disconnected(Timeout, "timed out")` locally; the
  peer is told the same.
* `disconnect(reason, text)` sends `Disconnect{reason, text}` reliably, then
  closes the transport peer gracefully; the peer's application gets
  `Disconnected(reason, text)`. If only the transport reports the loss, the
  message carries the transport reason and its name as text.
* **Protocol errors** (unknown or truncated reliable message, a message
  unexpected in the current state) close the connection with
  `ProtocolError`. Malformed unreliable packets are counted and dropped.

### 3.4 NetStats (net_graph)

`connection.stats()`:

| Field | Definition |
|---|---|
| `rtt_ms`, `jitter_ms`, `rtt_last_ms` | RFC 6298 smoothing (`srtt += (r − srtt)/8`, `rttvar += (|r − srtt| − rttvar)/4`) of samples taken when the newest packet is acknowledged, minus the reported ack delay |
| `loss_out_pct` | share of our last 256 resolved unreliable packets that were never acknowledged (from the ack bits) |
| `loss_in_pct` | the peer's sequence gaps over the last second |
| `choke_pct` | placeholder for the Phase 2 snapshot rate limiter: share of send opportunities reported skipped with `note_choked()` over the last second |
| `bytes_in/out_per_sec`, `packets_in/out_per_sec` | last complete second (10 buckets of 100 ms), connection-layer bytes (headers included, transport overhead excluded) |
| totals, `acked_packets`, `lost_packets`, `stale_dropped`, `malformed` | counters |

Transport-level numbers (ENet's own RTT estimate, payload bytes) are in
`Transport::peer_stats()`.

### 3.5 Wire format

All integers little-endian.

| Channel | Message | Layout |
|---|---|---|
| Unreliable | packet | `u8 0x01 \| 0x80 if ack valid`, `u16 sequence`, `u16 ack`, `u32 ack_bits`, `u8 ack_delay` (¼ ms, saturating), payload (≤ 1,190 bytes) |
| Reliable | Hello | `u8 2`, `u32 0x4D495247` ("GRIM"), `u32 protocol_version`, `u8 len`, name (≤ 31), `u8 len`, connect data (≤ 63, no controls) |
| Reliable | Welcome | `u8 3`, `u32 magic`, `u32 protocol_version`, `u32 client_id`, `u16 tick_rate`, `u16 len`, server info (≤ 255) |
| Reliable | Reject | `u8 4`, `u32 reason`, `u8 len`, text (≤ 127) |
| Reliable | Data | `u8 5`, payload (≥ 1 byte) |
| Reliable | Disconnect | `u8 6`, `u32 reason`, `u8 len`, text (≤ 127) |

The unreliable header is 10 bytes (`kNetUnreliableHeaderSize`), so the game
has `kNetMaxUnreliablePayload` = 1,190 bytes per packet.

## 4. ClockSync

Pure, deterministic arithmetic on caller-supplied times (no transport, no
clock reads), for the client's prediction and interpolation timing.

```cpp
ClockSync sync;                                   // ClockSyncConfig: tick_rate 64, interp 2 ticks, ...
on snapshot:   sync.add_sample(snapshot_tick, local_receive_time);
every frame:   sync.set_rtt(stats.rtt_ms / 1000, stats.jitter_ms / 1000);
               sync.update(local_now);
               cmd.tick       = sync.command_tick();         // server tick + rtt/2 + buffer
               render_time    = sync.interpolation_time();   // received server time - interp delay
               client_rate    = sync.command_time_scale(client_tick);
```

* Each sample gives `offset = local_time − tick / tick_rate` (clock difference
  plus one-way delay). The offset is smoothed exponentially
  (`offset_gain` 0.05) along server time.
* **Drift** (clock-rate difference) is the least-squares slope of the
  minimum offset of each 1-second window over the last 16 windows. Minimum-delay
  samples are barely affected by jitter (test: 200 ppm estimated within
  ±60 ppm under 20 ms of jitter, within ±50 ppm of 1,000 ppm without
  jitter); a jump of a window minimum by more than 10 ms (route change)
  restarts the fit instead of being read as drift.
* Outliers (more than `snap_threshold` = 250 ms from the prediction) are
  ignored when isolated and re-seed the filter after 4 in a row. Ticks that
  do not increase are ignored: call `reset()` on a new connection or map.
* The **presented** offset moves toward the filtered one by at most
  `max_slew` (5 %) of elapsed time, so `received_server_time()` and
  `interpolation_time()` are continuous and monotonic (`time_scale()` stays in
  [0.95, 1.05]); errors above the snap threshold (first sync, re-seed) snap.
* Outputs: `received_server_time()` (server time of the snapshots arriving
  now), `server_time()` = received + rtt/2, `server_tick()`,
  `interpolation_time()` = received − `interp_ticks`/rate (plan §8.6),
  `command_tick()` = ceil((received + rtt + 2·jitter)·rate +
  `command_margin_ticks`), `command_time_scale(client_tick)` (rate multiplier
  in [1 − max_slew, 1 + max_slew] converging a running client tick onto the
  target).

Measured in the unit test (64 Hz, 40–60 ms one-way delay, 200 ppm drift):
server-time error below 3.5 ms (mean below 1 ms) after 3 s.

## 5. Console

* `net_status`: every live transport (`describe()` line plus per-peer
  address, transport RTT/loss and bytes/messages) and every initialised
  `NetConnection` (role, state, name, RTT, jitter, loss in/out, choke, rates,
  sequence numbers). Transports and connections register themselves; the
  registry is mutex-protected so transports can live on worker threads, but
  `net_status` reads their statistics unsynchronised (main-thread diagnostic).
* Cvars: `net_timeout` (seconds, 0.5–3600, default 10) and the `net_fake*`
  set above. None is flagged CHEAT: conditioning only worsens the local
  player's own connection, and the server's settings are the admin's.

## 6. Robustness (plan §17)

* Every received size is checked before it is read: transports drop
  oversized messages, NetConnection parses with bounds-checked
  `ByteReader`s, string lengths are validated against their maxima and the
  remaining bytes, acks for unsent sequences are ignored.
* Malformed reliable traffic closes the connection (`ProtocolError`);
  malformed unreliable packets are counted and dropped.
* Queue growth is bounded (loopback 4/64 MiB, ENet 256 KiB per packet and
  4 MiB waiting per peer).
* ENet has no encryption or authentication and no challenge against address
  spoofing beyond its connect handshake: ENet servers must not be exposed
  publicly (ADR-0008); GNS brings those properties.

## 7. Threading

Transports and connections are single-threaded objects; separate instances
may run on separate threads (e.g. headless Spike C clients). ENet library
initialisation is reference-counted under a mutex; the `net_status` registry
is mutex-protected.

## 8. Memory

* Steady state allocates nothing in `engine/net` code: loopback queues and the
  conditioner's delay heaps and payload buffers (`MemTag::Network`) grow to
  their high-water mark and are then reused; NetConnection frames packets on
  the stack (unreliable, reliable ≤ 2 KiB) or in the thread's scratch arena
  (larger reliable messages); peer tables are sized by `listen()`.
* ENet allocates internally (C heap) per packet; see §2.2.

## 9. Tests

`grim_tests_net` (`tests/unit/net/`, about 3 s):

* `net_types_test`: address parsing/formatting (strict, hostile inputs), stats
  estimator, loss history, rate window, choke.
* `loopback_test`: ordering on both channels, data lifetime, server full,
  stale ids, shutdown/destruction notifications, early disconnect, limits,
  `net_status` output.
* `fake_net_test` (manual clock): exact lag, jitter distribution and
  reordering, unreliable loss rate (10 % ± 1 % over 10,000 messages),
  same-seed determinism, reliable delivery in order under 30 % loss,
  duplication, disconnect ordering, incoming conditions, cvar driving.
* `connection_test`: handshake, acks and ack bits across 65,535 → 0, loss
  resolution at the window edge, stale/duplicate drop without ack, hostile
  packets and handshakes, version mismatch, RTT over loopback, keepalive and
  timeout, clean disconnect with text, application reject, loss statistics
  under fake loss.
* `enet_test` (127.0.0.1, ephemeral ports, short timeouts): server + 3
  clients exchanging reliable/unreliable messages and a 100 KB fragmented
  message, limits, graceful disconnect reason, shutdown notice, protocol id
  mismatch, timeout of a frozen peer on both ends and of a connect to a closed
  port, NetConnection handshake/acks over UDP with fake lag, lingering
  shutdown delivering data and reason (client serviced on a thread),
  immediate reconnects, resolve. The exchange and reconnect cases run over
  `EnetTransport` and `GnsTransport`; one GNS case covers a full server's
  refusal reason, a taken port and misuse of the API.

The suite also passes under ASan + UBSan (`-DGRIM_SANITIZE=address,undefined`).
UBSan reports two signed `1 << 31` shifts inside ENet (`protocol.c`,
fragment bitmask; harmless on our targets); `tools/ci/ubsan.supp` suppresses
them, and the fuzz triplet (`third_party/vcpkg/triplets/x64-linux-grim-fuzz.cmake`)
turns those checks off for ENet, which comes from vcpkg (ADR-0015).
The ASan triplet (`x64-linux-grim-asan.cmake`) turns off two UBSan checks for
the GNS path, each for one port and with its reason there: `vptr` for
protobuf (GNS compiles its generated messages without RTTI, so the check
reports every one of them) and `alignment` for GameNetworkingSockets (it
reads its wire format through unaligned pointers). ASan checks both fully.
Under TSan (`dev.py test-tsan`) GNS shows one lock-order report: a new
connection's lock before the table lock, and the reverse at shutdown. Both
happen only under the library's global lock, so `tools/ci/tsan.supp`
suppresses that pair by the function that takes the first order.
* `clock_sync_test`: convergence under jitter and drift, exact drift without
  jitter, determinism, slewed route change, ignored spike, re-seed on a
  lasting jump, reset, stale samples, command tick and time scale.

## 10. Deviations from ADR-0008 and open items

* **Reliability is the transport's for now.** ADR-0008 places our own
  reliable-ordered and fragmentation layer above plain datagrams, with the
  conditioner dropping reliable traffic to exercise retransmission. Phase 0/1
  uses the transport's reliable channel (ENet reliable; loopback is lossless)
  and the conditioner emulates reliable loss as retransmission delay. The
  NetConnection API (`send_reliable`) does not change when the own layer
  lands (Phase 2, before GNS), which also removes the 256 KiB transport limit.
* GNS challenges addresses before Hello. ENet only has its connect handshake.
* `choke_pct` is a placeholder until the snapshot rate limiter exists.
