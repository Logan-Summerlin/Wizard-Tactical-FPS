# ADR-0008: Transport abstraction: ENet and loopback now, GameNetworkingSockets for release

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, network and server engineer |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §4.4, §8.2, §8.11, §17](../PROJECT_PLAN.md#82-protocol-layers); [architecture.md §1, §8](../design/architecture.md#8-main-loops); ADR-0007, ADR-0012 |

## Context

The release game needs encrypted, authenticated UDP connections, protection
against spoofing and DDoS, and (on Steam) relayed connections that hide server
addresses. Valve's GameNetworkingSockets (GNS, BSD-3) provides all of that,
but it is a large dependency to build (its standalone build needs protobuf and
a crypto backend). Phases 0–2 need something that works on day one: Spike C runs
ten headless clients, the sandbox and listen server need an in-process path,
and developers must test under bad network conditions every day (§8.11).
Offline practice with bots must exercise the same networked code path as
online play (§5.3).

## Decision

* `engine/net` defines a **small transport interface** (one of the few virtual
  seams allowed by ADR-0001): listen, connect, disconnect, send a datagram of
  **≤ 1,200 bytes** to a connection, poll received datagrams and connection
  events, and report statistics (RTT, loss, bytes in and out).
* Three implementations:
  * **Loopback:** in-process queues between a client and a server in the same
    process; used by the listen server, offline practice, Spike C's
    single-process mode and the prediction-consistency test.
  * **ENet** (1.3.18, MIT): plain UDP for Phases 0–2 (LAN, lab and internal
    internet tests). Not shipped.
  * **GameNetworkingSockets:** replaces ENet before the Phase 2 internet
    playtests close and is the only shipped internet transport; encryption and
    authentication come from it; Steam Datagram Relay is enabled with Steam
    integration (Phases 4–5).
* **Channels are ours, above the transport:** unreliable sequenced (user
  commands, snapshots), reliable ordered (gamestate, config strings, chat, buy
  requests, round events, rcon) and fragmented (initial gamestate) are
  implemented once in `engine/net` on top of datagrams, so behaviour, message
  sizes and diagnostics are identical on every transport.
* A **network conditioner** sits between the channel layer and any transport, on
  both client and server: `net_fakelag` (ms), `net_fakeloss` (%),
  `net_fakejitter` (ms), with a seeded RNG so a loss pattern can be replayed.
  It also drops reliable traffic, so retransmission is tested too.
* The connection handshake (challenge, protocol version, gamestate, `begin`) is
  ours as well and identical on all transports.

## Consequences

### Positive

* Networking work starts in Phase 0 without waiting for the GNS build.
* Listen servers, offline bots and tests run exactly the online code path.
* Fake lag, loss and jitter are always available, so bad-network behaviour is
  tested daily, deterministically.
* Swapping ENet for GNS touches one implementation file, not the game.

### Negative

* We maintain our own reliability and fragmentation layer instead of using the
  transports' built-in reliable modes (a few hundred lines with tests).
* Two UDP transports coexist for part of Phase 2; ENet has no encryption, so
  ENet servers must not be exposed publicly.
* The GNS build (protobuf, crypto backend) adds build complexity in Phase 2;
  it comes through vcpkg then, per ADR-0015 (vendoring per ADR-0012 until then).

## Alternatives considered

| Option | Why not |
|---|---|
| GNS from day one | Slows Phase 0; Spike C does not need encryption. |
| ENet for release | No encryption or authentication, no relay network. |
| Use each transport's own reliable channels | Different semantics and buffering per transport; the conditioner could not drop reliable traffic below them; harder to compare transports. |
| Raw UDP sockets for release | We would rebuild encryption, authentication and relay support ourselves. |
| yojimbo / netcode.io | Good fit technically, but GNS adds relay support and Steam integration, which the release plan needs. |

## Phase 0 evidence and validation

* ENet 1.3.18 is pinned (vendored in `third_party/enet` until ADR-0015, now
  the vcpkg registry port); GNS is deliberately deferred
  (`third_party/VERSIONS.md`).
* Spike C (Phase 0 gate) runs over the loopback and ENet transports with the
  conditioner at 100 ms and 2% loss.
* Phase 2: the same match runs over ENet and GNS with identical snapshot sizes
  (within header differences) before ENet is retired.

## Revisit triggers

* GNS cannot be built for one of the target platforms, or its licence or
  dependencies change.
* Steam distribution is dropped (relay no longer needed; GNS still provides
  encryption).
* The channel layer shows bugs that a transport-native reliable mode would avoid.

## References

* PROJECT_PLAN §8.2 (protocol layers), §8.11 (diagnostics), §17 (network security).

## Online validation (O7)

The encrypted GNS backend and ENet ran the same two-client Spike C matrix
on Linux. Both passed the 100 ms / 2% loss gate and completed the 200 ms /
5% row. The clean-link snapshot sizes matched (83 B mean, 112 B p95, 141 B
maximum). This validates the interface locally. See the [online report](../status/online.md)
for measurements, sanitizer findings and outstanding WAN checks.
