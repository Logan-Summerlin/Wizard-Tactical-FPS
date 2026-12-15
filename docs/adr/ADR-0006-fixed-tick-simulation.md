# ADR-0006: Fixed 64 Hz simulation tick with variable-rate rendering

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, network and server engineer, gameplay engineer (movement) |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §5.4, §7.1, §8](../PROJECT_PLAN.md#54-main-loop-and-timing); [movement-metrics.md](../design/movement-metrics.md); [sunder-rules.md §3, §5](../design/sunder-rules.md); ADR-0001, ADR-0007, ADR-0012 |

## Context

GoldSrc ran its movement once per rendered frame, so jump height and speed
depended on the frame rate (the `fps_max 100` era). A competitive game needs
identical physics for every player, client prediction that matches the server,
golden tests that reproduce movement exactly, and a server tick that fits the
budget (≤ 2 ms per tick for 10 players, 12 minions and 60 projectiles). At
the same time players want uncapped frame rates and the lowest possible
mouse-to-photon latency.

## Decision

* **Simulation runs at a fixed 64 Hz** on server and client
  (`grim::kTickRate`, `kTickSeconds = 1/64`); `sv_tickrate 128` is an option
  for LAN and tournaments. 1/64 s is exact in binary floating point, so tick
  time never drifts.
* **Rendering is uncapped** (`fps_max 0`). The client accumulates frame time
  (clamped to 0.25 s per frame), runs whole ticks, then interpolates the local
  player between the last two predicted ticks and renders remote entities at
  `server_time − interp_delay` (2/64 s by default, ADR-0007).
* **Mouse look is applied every frame**; the view angles at tick time go into
  the `UserCmd`.
* **Sub-tick firing:** each `UserCmd` carries `fire_fraction` (0–255), the
  moment within the tick when the cast button was pressed, with the view angles
  at that moment. Lag compensation rewinds to `tick + fraction` (ADR-0007).
* **Shared simulation code is deterministic given its inputs** (`game/shared`):
  no mutable globals, no wall-clock reads, RNG streams seeded by
  `(match seed, player, command number)` or `(tick, entity)`, `-ffp-contract=off`
  and `/fp:precise`, never fast-math, and the `grim::det_sin`, `det_cos`,
  `det_atan2` functions instead of the C library's trigonometry. Exact
  cross-platform bit equality is not required (the server is authoritative);
  consistency keeps prediction errors near zero.
* **Gameplay timers are stored in ticks**, converted from seconds once with
  `ceil(seconds × tick_rate)` ([sunder-rules.md §3.1](../design/sunder-rules.md#31-durations-in-ticks)).

## Consequences

### Positive

* Movement is identical at every frame rate; prediction re-simulates exactly the
  ticks the server runs.
* Golden movement tests are possible: recorded `UserCmd` streams produce the same
  trajectories on every compiler within a 1/64 u tolerance (ADR-0012).
* Per-frame mouse look keeps aim latency at render rate, not tick rate.
* 64 Hz halves server CPU and bandwidth compared with 128 Hz, inside §3.6–3.7 budgets.

### Negative

* Movement input is quantised to 15.6 ms; shots are not (fire fraction).
* The local player is shown up to one tick behind its newest predicted state
  (interpolation), and remote entities 31 ms in the past.
* `fire_fraction` is client-supplied: the server bounds it and never lets it
  decide who survives a same-tick trade ([sunder-rules.md §5](../design/sunder-rules.md#5-end-of-round-evaluation-tick-order)).
* `sv_tickrate 128` doubles server CPU and snapshot bandwidth; it is an option,
  not the default.

## Alternatives considered

| Option | Why not |
|---|---|
| Variable time step (simulate per frame) | Frame-rate-dependent physics and unfair movement; no exact prediction. |
| 128 Hz by default | Doubles server cost and bandwidth for a small hit-registration gain that sub-tick firing already provides; kept as an option. |
| 60 Hz | Not exactly representable in binary (1/60), and no advantage over 64. |
| Full sub-tick simulation of every input | Much more complex prediction and lag compensation; more client-controlled timing to validate. |

## Phase 0 evidence and validation

* `engine/core/math_scalar.h` implements `det_sin`, `det_cos`, `det_atan2`
  (measured maximum error ≤ 6e-8 for sin/cos against a documented bound of
  1e-6, ≤ 2.4e-7 for atan2), `engine/core/time.h` implements the fixed-step
  accumulator with the 0.25 s clamp, and the build sets `-ffp-contract=off` /
  `/fp:precise` everywhere.
* The movement metrics sheet simulates pmove at 64 Hz with the half-gravity
  integrator: the sampled jump apex is 44.97 u against 44.99 u analytic and the
  air time 43 ticks, so the tick model reproduces the plan's numbers.
* Spike B (movement feel panel) and Spike C (prediction under 100 ms / 2% loss)
  validate the tick and prediction model at the Phase 0 gate; the Phase 1 gate
  requires golden movement tests green on every compiler.

## Revisit triggers

* Phase 2 blind hit-registration satisfaction below 80% at 80 ms that sub-tick
  firing cannot fix: consider 128 Hz by default.
* Server tick time above 2 ms at 64 Hz for a full match.
* Prediction errors in normal play (no packet loss) above zero in the loopback
  consistency test.

## References

* PROJECT_PLAN §5.4 (main loop), §8.3 (user commands), §8.7 (lag compensation).
* Glenn Fiedler, *Fix Your Timestep!* (Appendix C reading list).
