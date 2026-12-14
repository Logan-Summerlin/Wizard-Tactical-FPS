# ADR-0007: Authoritative server, snapshots, prediction and lag compensation

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, network and server engineer, gameplay engineer, game designer |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §8, §17](../PROJECT_PLAN.md#8-networking); [sunder-rules.md §5](../design/sunder-rules.md#5-end-of-round-evaluation-tick-order); ADR-0005, ADR-0006, ADR-0008, ADR-0010 |

## Context

SPELLSTRIKE is a 5v5 competitive game played over the internet at 30–150 ms
round-trip time. Hits must feel instant, positions must agree, and outcomes
must not be decided by the client: wallhacks, speed hacks and forged hits are
the main threats a community-run game faces (§17). The game also adds things a
classic shooter does not have: projectiles of very different speeds, area
fields, summoned minions and reveals, all of which must replicate cheaply and
predictably. Bandwidth target: ≤ 40 KB/s per client (Phase 2 gate); server
cost: ≤ 2 ms per 64 Hz tick for a full match.

## Decision

The game uses the **Quake 3 / Source model**, adapted to spells:

1. **The dedicated server is authoritative** for every outcome: positions,
   health, wards, gold, charges, cooldowns, spells, minions and round state.
   Clients send intent only (`UserCmd`, ADR-0006), each packet repeating the
   previous two commands. The server validates command timing, angles, cast
   intervals, resources, buy rules and objective positions.
2. **Snapshots:** each tick the server sends each client a snapshot
   **delta-encoded against the last snapshot that client acknowledged** (ring of
   32 per client; baselines if none), using **netfield tables** (changed bit
   per field, last-changed-field index, zero run-length) and bit-packing
   (`grim::BitWriter`/`BitReader`). Positions are 18-bit fixed point at
   1/8 u. **Projectiles replicate trajectories** (base, velocity, gravity type,
   start tick), re-sent only on bounce, impact or correction; area fields
   replicate a spawn event only.
3. **Client prediction** of the local player's movement, casts, resources and own
   projectiles: on each snapshot the client restores the acknowledged state and
   replays unacknowledged commands; visual errors are smoothed over 100 ms;
   predicted projectiles carry a `predict_id` and merge with the authoritative
   one. **Hit confirmation is server-driven**: hit markers, damage numbers,
   kill feed and death come only from the server.
4. **Interpolation** of everything else at `cl_interp_ratio / tick_rate`
   (default 2/64 s), extrapolating at most 2 ticks on loss.
5. **Lag compensation by delivery class:** hitscan, beams and melee rewind
   hitboxes to `cmd.tick − interp + fire_fraction`, capped by `sv_maxunlag`
   (200 ms); fast projectiles (≥ 4,000 u/s) are swept against progressively
   rewound hitboxes for their first `min(latency, 100 ms)`; slow projectiles
   and thrown runes get a forward catch-up of `min(RTT/2, 50 ms)`; area fields
   are not rewound.
6. **Server-side fog of war:** each client receives only enemies in the PVS of
   its eye (ADR-0005), refined by line-of-sight rays at 32 Hz against
   velocity-expanded bounds, with smoke-like fields and barriers as occluders;
   sounds are sent only within their audible radius; the radar shows only
   enemies a teammate sees.
7. **Same-tick rules are fixed and order-independent**: damage within a tick is
   applied, deaths are resolved at the end of the combat step, so trades
   happen; the round-end pipeline is specified tick by tick in
   [sunder-rules.md §5](../design/sunder-rules.md#5-end-of-round-evaluation-tick-order).
8. Messages are versioned by a protocol number; every size and index read from
   the network is bounds-checked; packet parsers are fuzzed.

## Consequences

### Positive

* Cheats that change outcomes need to fool server validation; wallhacks see only
  what is about to become visible.
* Responsive local movement and casting at any ping within `sv_maxunlag`.
* Bandwidth stays at about 10–24 KB/s typical and ~58 KB/s worst case
  (plan §8.9 estimate), well under the 96 KB/s default `rate`.
* A well-documented model: decades of public material and our own team's experience.

### Negative

* **Peeker's advantage** and "shot behind the wall" deaths are inherent to
  lag compensation; mitigated by 64 Hz, low interp, the 200 ms cap and
  regional servers.
* Prediction requires `game/shared` determinism discipline (ADR-0006) and doubles
  the testing surface (client and server paths).
* Fog of war costs server CPU (≈ 9,600 traces/s, budgeted < 1 ms per tick)
  and needs care to avoid pop-in (the expanded-bounds margin).
* Every new replicated feature needs a netfield table entry and a prediction
  decision (predicted, interpolated or event-only).

## Alternatives considered

| Option | Why not |
|---|---|
| Deterministic lockstep or rollback (GGPO-style) | Needs bit-exact cross-platform determinism, sends every player's inputs (and therefore information) to every client, so fog of war is impossible; input delay or rollback of ten players is costly. |
| Client-authoritative hits ("favour the shooter" fully) | Trivial to cheat; not acceptable for a competitive game. |
| Full world state to every client (no relevancy) | Makes wallhacks complete; bandwidth grows with entity count. |
| Peer-to-peer or listen-server-only play | Host advantage, NAT problems, no trusted authority for ranked play. Listen servers stay for casual and offline use, over the loopback transport (ADR-0008). |
| Rewind everything, including slow projectiles and fields | Projectiles that "jump" on spawn and fields that appear in the past feel wrong; the per-class table is the established compromise. |

## Phase 0 evidence and validation

* `engine/core/bitstream.h` (`BitWriter`, `BitReader`, bounds-checked) is
  implemented with unit tests; the netfield delta codec builds on it.
* **Spike C** (Phase 0 gate): ten headless clients and a server with prediction
  stay stable at 100 ms RTT and 2% loss through the fake-lag conditioner
  (ADR-0008); results recorded with the
  [hardware-lab.md](../design/hardware-lab.md#phase-0-gate-spike-c) template.
* Phase 2 gate: 10-player internet Skirmish at 64 Hz, blind hit-registration
  satisfaction ≥ 80% at 80 ms, ≤ 40 KB/s per client, server ≤ 2 ms per tick.

## Revisit triggers

* Hit-registration satisfaction below 80% at 80 ms, or the hit-registration
  disagreement telemetry (§8.11) above 1% of shots in normal conditions.
* Snapshot bandwidth above 40 KB/s per client in typical play.
* Fog-of-war cost above 1 ms per tick, or visible pop-in reported by playtesters.

## References

* PROJECT_PLAN §5.7 (entity model, netfields), §8 (networking), §17 (anti-cheat).
* Yahn Bernier, *Latency Compensating Methods in Client/Server In-game Protocol
  Design and Optimization*; Quake 3 network model write-ups (Appendix C).
