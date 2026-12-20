# ADR-0021 — Online play with a friend

| Field | Value |
|---|---|
| Status | Accepted for implementation, 2026-12-20 |
| Decision scope | [Online plan](../ONLINE_PLAN.md), after the offline MVP (ADR-0019) |
| Responsible roles | Technical director, network and server engineer, gameplay engineer |

## Context

Friends need a reachable private Sunder server. The existing offline game already supplies the simulation, bots, prediction and loopback connection.

## Decision

Follow O0–O8 in the plan. Establish access and build checks before hostname entry, the menu, team selection and hosting. Use GameNetworkingSockets for public UDP before enabling administration. Retain loopback offline and ENet for private testing. Defer every item in §1.2, including discovery, matchmaking, accounts, P2P, relay, anti-cheat, Skirmish and voice.

## Consequences and alternatives

GNS without ICE uses the IP challenge and encrypted sessions. IP_AllowWithoutAuth permits peers without certificates. It protects against passive observation, while an active impersonator could still collect credentials. Use unique passwords. A VPN would add client setup and ENet alone exposes credentials. Home hosting still requires forwarding. Review this decision if certified identities, relay service or NAT traversal become necessary, or a release triplet fails to link.
