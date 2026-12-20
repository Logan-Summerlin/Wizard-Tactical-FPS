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

## Review of 2026-12-20

A review of the O0–O8 change against the plan, with the pinned manifest build this time (GameNetworkingSockets 1.6.1, protobuf and OpenSSL from vcpkg). One Linux machine, GCC 13.3 and Clang 18.

### Fixed

| Problem | Fix |
|---|---|
| CI `windows-msvc`: 474 unresolved `__imp_… google::protobuf` symbols. The registry port of GNS leaves `PROTOBUF_USE_DLLS` defined, and the project's Windows triplets build protobuf as a static library. | Overlay port `third_party/vcpkg/ports/gamenetworkingsockets` passes `Protobuf_USE_STATIC_LIBS=ON` for a static triplet. Not built here (no MSVC on this machine); the `windows-msvc` job of CI builds, links and passes its tests with it. |
| CI `linux-asan`: UBSan stopped `unit_net` inside protobuf (`vptr`: GNS compiles its generated messages without RTTI), and then inside GNS (unaligned loads and stores of its wire format). | The ASan triplet turns off `vptr` for the protobuf port and `alignment` for the GNS port, each with its reason. ASan checks both ports fully. |
| CI `mingw-syntax`: the GNS headers were not on the include path and `GAME_BUILD_ID` was not defined. | `tools/ci/mingw_check.py` adds both. |
| CI `lint`: the tool tests (hidden behind the trailer step) failed 12 cases, because the fixture of `test_check_arch.py` had no `tp_gns`; clang-tidy (never reached) had 13 findings in the new code. | Fixture updated. Findings fixed: one possible null call in `disconnect_all`, a copyable `GnsTransport`, a duplicated side table in the menu, names. |
| `jointeam auto` moved a player who was alone (or had as many humans on both sides) from Wardens to Covenant. | A tie keeps the side the server assigned (sunder-rules §10). Regression test in `sv_map_cycle_stress_test.cpp`. |
| `reconnect` after `connect <host> <password>` sent no password and was refused. | The password on the command sets the `password` cvar. Checked with the graphical client against a live server. |
| Every timeout showed "is the server running the same build?", also a connection lost in the middle of a game. | Only a connect that was never answered shows the hint (and "check the address"). Test in `netsim_test.cpp`. |
| GNS had no test for a full server, a taken port or a reconnect, and the dedicated server did not say which transport it runs. | The reconnect test runs over both transports; one GNS test covers the rest; the server logs `ds: transport gns (encrypted)`. |

### Verified here

- The manifest build finishes: `cmake --preset linux-gcc` installs GNS 1.6.1 from the overlay port; 683 targets, 0 warnings on GCC 13.3 and on Clang 18.
- `ctest`: 54 of 54 on linux-gcc and linux-clang, and 54 of 54 on linux-asan with CI's ASan and UBSan options. Network suite: 51 cases; netsim, protocol and game suites pass.
- Replay goldens: 17 of 17 scenarios, both content demos. No golden changed.
- Rendering (`dev.py test-render --xvfb`, llvmpipe): 57 of 57 cases, `online_join` included; client smoke 9 of 9.
- ThreadSanitizer (`dev.py test-tsan`: Clang 18, instrumented GNS, protobuf and OpenSSL): 54 of 54 tests, the 10-client match and the dedicated server with bots show no report; so does a 4-client match over GNS. Before that, GNS alone produced nine lock-order reports in the network suite, all one pair of locks inside the library that its global lock keeps apart; `tools/ci/tsan.supp` suppresses that pair with the reason.
- Package: `tools/package.py` from the linux-gcc build (a development build, not `linux-release`) holds `coop.cfg`, `HOSTING.md`, `spike_netsim` and the licences of GNS, protobuf, abseil and OpenSSL; `package_smoke.py` passes 5 of 5 steps on the extracted archive.
- CI on commit 1831184: all nine push jobs pass (linux-gcc, linux-clang, linux-server, linux-asan, mingw-syntax, windows-msvc, content, fuzz, lint).
- Lint: clang-format (whole tree), clang-tidy 18 on every file of the change, architecture, suppressions, doc references, 334 tool tests, MinGW syntax (231 compiles, 0 failed).
- A live `spellstrike_ds +exec coop.cfg` over GNS: two headless clients with the password joined and chose a side; a client without it got "wrong password"; a private `coop.cfg` in the user directory overrode the shipped sample; neither secret appeared in the server's output, its log file or `cvarlist`; a server quit reached both clients as "server shutting down".
- The graphical client under Xvfb: `connect` with a password, `rcon status` with the output returned, `rcon bot_difficulty 2`, `reconnect`. An ENet server and a GNS client: the client reports no answer with the hint.

### Still open

- **The trailer check on the first commit.** Commit 4a3acb7 changes `tools/ci/arch_rules.json` without a `QA-Gate-Change:` trailer, so `check_goldens` fails for every range that contains it (a pull request to `main` included). Only rewriting that commit message fixes it; that is the owner's decision.
- Windows: CI's `windows-msvc` job is green (build, no warnings, unit tests). The Windows package (`windows-release`, the release workflow) and a Windows client joining a server were not run.
- Everything a second machine or a public host must show (plan §9): two humans from separate networks through the menu, cloud bandwidth and prediction, the source-address challenge, a packaged build on both platforms.
- Known limits, accepted for a private game: a listen server with `sv_password` set refuses its own local client; an `sv_password` longer than 58 characters minus the build id cannot be sent (the client says "password too long"); remote console output is cut at 64 lines; the lockout table holds 256 addresses, so more distinct addresses than that can evict a blocked one.
