# Online play implementation and acceptance report

The [online plan](../ONLINE_PLAN.md) has code for O0–O8. Release acceptance remains open. All measurements below used a single Linux machine. See the [hosting guide](../../tools/package/HOSTING.md) for a private game.

## Milestone results

| Milestone | Implementation and local evidence |
|---|---|
| O0 | ADR-0021 records scope and ordering. D-38 leaves P2P open. The example config identifies inactive options. |
| O1 | Bounded Hello data, secret cvars, password comparison and an address-based failure window. Tests cover malformed data, good, wrong and missing passwords, lockout and expiry. |
| O2 | Protocol v3 checks the advertised build before admission and build and simulation versions at gamestate. Codec and netsim tests cover matching and mismatched builds. Full-server rejection has a separate test. |
| O3 | Tests cover numeric addresses, localhost with a port and retention of the original address. A graphical client joined by hostname and saved the address without credentials. |
| O4 | Play Online supports keyboard and mouse editing, masked password, side selection, progress, cancellation and disconnect. Tests cover editing, length bounds and cancellation. The new online_join render passed. |
| O5 | A server test switched sides in warmup, replaced a bot, counted five players per side and refused a live switch. Two headless clients joined Wardens. The director test covers two human holds. The overtime replay now records a warmup switch. |
| O6 | The package includes coop.cfg, HOSTING.md and spike_netsim. The sample explicitly selects Sunder because the engine defaults to sandbox. Version, menu and 60-second server smoke passed with staged binaries and loose assets. Two authenticated clients received snapshots and a third without credentials was refused. |
| O7 | Encrypted direct-IP GNS is the default. ENet remains selectable for private tests. A passive check of 656 local UDP datagrams (110,211 bytes) found no readable password, auth field, map or player name. The address challenge is supplied by GNS. Server identity is uncertified. |
| O8 | Remote console codecs and permission checks cover incorrect and correct secrets and refusal on an unencrypted connection. A graphical client received status output and the server recorded a normal quit with zero timeouts. |

## Local transport comparison

Two clients on ashford_gb, 12 seconds per matrix row, zero disconnects. Bandwidth is average downstream per client. A preliminary three-second run during compilation missed the gate. These results are sensitive to load.

| Transport | Simulated RTT / loss | Snapshot mean / p95 / max (B) | Prediction errors | KB/s |
|---|---|---|---|---|
| GNS | 0 ms / 0% | 83 / 112 / 141 | 0% | 5.96 |
| ENet | 0 ms / 0% | 83 / 112 / 141 | 0% | 5.96 |
| GNS | 100 ms / 2% | 95 / 128 / 177 | 0% | 6.58 |
| ENet | 100 ms / 2% | 93 / 144 / 177 | 0.071% | 6.47 |
| GNS | 200 ms / 5% | 140 / 192 / 233 | 0.281% | 9.19 |
| ENet | 200 ms / 5% | 105 / 160 / 197 | 0% | 6.85 |

Both passed the 100 ms gate. The clean-link sizes matched. The high-loss run showed larger GNS snapshots and more prediction errors. Repeat over a real WAN before drawing performance conclusions.

## Verification and open gates

- Linux GCC 14.2 passed 49 network, 26 protocol, 18 netsim, 80 game, 43 client, 69 bot and 33 enabled replay cases. One replay case was skipped. Both network fuzz corpora passed (105 and 95 inputs). Architecture and 22 package tests passed.
- All 20 normal bot matches ended. Covenant won 47.1% of 429 rounds and both demos were deterministic. Hard beat easy in 95.6% of 136 rounds across ten skill matches.
- Rendering passed 56 of 57 cases. hall_aniso16 scored 0.991942 against 0.995. The unchanged revision produced identical RGB pixels here with Mesa 25.0.7 and LLVM 19. The reference uses Mesa 25.2.8 and LLVM 20. No threshold or existing image was changed.
- GCC ThreadSanitizer with instrumented GNS 1.6.1 passed network assertions but reported three potential lock-order inversions involving GNS connection and table locks. Investigate upstream and repeat on the supported sanitizer preset before release. No suppressions were added.
- The full manifest build did not finish. Local builds used source-built static GNS 1.6.1 without ICE, system protobuf and OpenSSL, SDL 3.2.26 and cached dependencies. The pinned dependency build, release archives, Windows static linking, Clang, MSVC, remaining quality gates and independent golden review are outstanding.
- No public host or independent player networks were available. Cloud bandwidth and prediction, two humans completing an MR8 game from separate networks through the menu, and verification of the source-address challenge remain open.
