# SPELLSTRIKE — Online Plan: "Play with a friend"

> **Status** Accepted for implementation in [ADR-0021](adr/ADR-0021-online-play.md).
> See the [validation report](status/online.md) for outstanding acceptance checks.
> Sections 2 and 3 describe the starting point and rollout.

> **Inputs:** [net.md](design/net.md), [netcode.md](design/netcode.md),
> [ADR-0008](adr/ADR-0008-transport-abstraction.md) (transport abstraction,
> GameNetworkingSockets for release), [packaging.md](design/packaging.md),
> [sunder-rules.md §10](design/sunder-rules.md#10-warmup-ready-up-and-match-start),
> [bots.md](design/bots.md), PROJECT_PLAN §8, §17 and §19.

---

## 1. Goal

**One sentence:** two players (up to ten) start the downloaded game, choose
**Play Online → Join**, type the server's name and password, and play a full
Sunder match on one dedicated server on the internet, both on the same side,
with bots filling every free slot, and with **no VPN, Tailscale or other extra
software**.

### 1.1 What "done" means for the players

1. The server owner runs `spellstrike_ds +exec coop.cfg` on a small Linux
   cloud server (or at home with a forwarded port, §6) and opens UDP 27500.
2. Each player opens the game: **Play Online → Join**, enters
   `play.example.org` (or an IP address) and the password, picks a side
   (or "with my friend": `auto`), **Connect**.
3. Both land on the same side in warmup; bots fill both teams to five; the
   match starts when both type `ready` (or the warmup timer ends).
4. A player with a different build gets a clear message ("the server runs
   build m9-…, you have m8-…"), not a desync.
5. A stranger who finds the address cannot join without the password, cannot
   read the password off the wire, and cannot take the server over.

### 1.2 What this plan is not

No server browser or master server, no matchmaking, no accounts, no NAT
punch-through or peer-to-peer play, no Steam Datagram Relay, no anti-cheat,
no Skirmish mode, no voice chat. Each is a later Phase 2–5 item
(PROJECT_PLAN §19.1, §19.4).

---

## 2. Do we still need Tailscale?

| After | Server in the cloud (public IP) | Server at home (behind a router) |
|---|---|---|
| Today | Yes, or a cloud firewall that admits only your two home IPs: no password, no encryption | Yes (a VPN avoids port forwarding) |
| O1–O4 (password, version check, host names, Join screen) | **No VPN needed to connect.** Open UDP 27500 and set `sv_password`. Strangers cannot join. Residual risk: ENet is unencrypted, so the password travels in clear text, and there is no anti-spoofing; ADR-0008 says ENet servers must not be exposed publicly. Acceptable for short private sessions; keep the firewall allowlist if your IPs are stable | Port-forward UDP 27500 on the router, use a dynamic-DNS name; same residual risk |
| O7 (GameNetworkingSockets) | **No VPN, and safe to leave open:** encrypted connections, a challenge against spoofed addresses, the password is never visible on the wire | Port forwarding is still needed. Only peer-to-peer (GNS's ICE feature with a signalling service, not in this plan) would remove it |

**Recommendation:** a small cloud server, O1–O4 first (playable without a VPN
within days), O7 before the server stays up unattended.

---

## 3. Where we start (December 2026)

| Area | Exists today | Gap |
|---|---|---|
| Dedicated server | `spellstrike_ds` over ENet UDP, port 27500, in the playtest package; console on stdin (`apps/spellstrike_ds/main.cpp`) | Hosting instructions and an example config for an internet server |
| Bots with humans | `mp_bots 1` fills both teams to `mp_team_size`; a joining human replaces a bot of their team (`sv_bots_make_room`, `game/server/sv_bots.cpp`) | — |
| Team of a human | `mp_humanteam auto|covenant|wardens`: one server-wide setting (`sv_join_team`, `game/server/sv_mode.cpp`) | Each player chooses; `jointeam` does not exist; sunder-rules §10 allows team changes in warmup |
| Handshake | NetConnection `Hello{magic, protocol_version, name}` → `accept`/`reject` (net.md §3.1); the server accepts every Hello that fits (`handle_message`, `game/server/sv_net.cpp`) | No password; `sv_password` in `content/cfg/server.cfg` is read by nothing (nor are `rcon_password` and `sv_pure`) |
| Version check | `kNetGameProtocol` must match; the map checksum must match | The client ignores `NetGamestateInfo::sim_version`; no build id; mismatched item definitions are not detected |
| Connect | `connect <a.b.c.d[:port]>` in the console (`cmd_connect`, `game/client/cl_main.cpp`) uses the strict `NetAddress::parse` | Host names (`EnetTransport::resolve` exists but is unused there); no menu screen; the last server is not saved |
| Menu | Main, Play Offline, Settings…; row kinds Button, Value, Slider, Bind, Text (`game/client/cl_menu.h`) | No text-entry row (`text_input_start` exists in `engine/platform`) |
| Transport | Loopback and ENet behind `Transport` (ADR-0008); reliability is the transport's (net.md §10) | GameNetworkingSockets: no encryption, no challenge |
| Admin | Server console on stdin only | rcon (PROJECT_PLAN §17: only over authenticated channels) |

---

## 4. Principles

1. **Engine stays general (ADR-0016).** The engine learns "a Hello may carry
   connect data" and "a GNS transport"; what a password is, and its cvars,
   live in `game/`. Nothing in `engine/` names Sunder, teams or bots.
2. **One code path.** Offline play keeps using the loopback listen server; the
   online path is the same `NetServer`/`NetClient` code with another
   transport (ADR-0008).
3. **Nothing before its first use (ADR-0018).** No server browser, master
   server or P2P until a milestone needs them.
4. **Secrets never reach logs, demos, `status`, `cvarlist` or `config.cfg`.**
5. Definition of Done as in [quality.md](design/quality.md): tests for each
   behaviour, fuzz corpus for each decoder change, `test-replay` for
   simulation changes, `test-render --xvfb` for client changes, `test-tsan`
   for threads, docs updated.

---

## 5. Milestones

Sizes as in MVP_PLAN §6: S (days), M (about a week), L (weeks).
O1–O4 make online play work without a VPN; O5–O6 make it pleasant and
documented; O7 makes it safe to leave open; O8 is optional.

```text
O0 ─► O1 ─► O2 ─► O3 ─► O4 ─► O5
              │                  └─► O6 (hosting kit, needs O1–O5)
              └──────────────────────► O7 (GNS) ─► O8 (rcon, optional)
```

### O0 — Scope record (S)

* ADR-0021 "Online play with a friend": accepts this plan, its order and its
  cut list (§1.2); notes that it follows the MVP (ADR-0019 decision on order).
* MVP_PLAN §12 and PROJECT_PLAN §19.1 link here; open-decisions.md gets a
  D-number for "home hosting without port forwarding (P2P)" (open, §2).
* `content/cfg/server.cfg`: comment out `rcon_password` and `sv_pure` until
  O8 and a later pure-server milestone implement them (today they suggest
  protection that does not exist).

### O1 — Server password (S)

**Engine (`engine/net`, generic):** the Hello carries an optional
*connect data* string (≤ 63 bytes, length-checked like the name) next to the
client name. `NetConnection::init_client` takes it; the server application
reads it from `hello()` on `ClientHello`. Wire change: the Hello layout in
net.md §3.5 gains `u8 len, data`; the reject text and reasons are unchanged.

**Game:**

* `sv_password` (server cvar, empty = no password) and the client cvar
  `password` (not archived, not userinfo). The client sends it as connect
  data.
* `handle_message` / `ClientHello` (`game/server/sv_net.cpp`): when
  `sv_password` is set and the data differs (constant-time compare), reject
  with a new `kNetGameDisconnectBadPassword` (256 + 5), text
  "wrong password". Log the address and "bad password", never the text.
* Rate limit: after 5 wrong passwords from one address in 60 s, reject that
  address for 60 s without comparing (fixed-size table, no per-tick
  allocation).
* The cvar value is hidden from `cvarlist`, `status` and the server info
  string (a cvar flag or a special case: decide in the change, record it in
  core.md).
* Bump `kNetGameProtocol`.

**Tests:** `connection_test` (Hello with data, over-long or control-character
data rejected); a `sv_net` test with a password set (right, wrong, empty,
rate limit); netsim with a password; the `net_fuzz` corpus gets Hellos with
connect data. **Docs:** net.md §3.1 and §3.5, netcode.md §2 and §5.4.

### O2 — Build and version check (S)

* `NetGamestateInfo` gains `build_id` (the `GAME_BUILD_ID` string, "dev" for
  developer builds) and the client **checks** `sim_version` and `build_id`;
  on a mismatch it disconnects with a new `kNetGameDisconnectVersion`
  (256 + 6) and the text "the server runs build X, you have Y".
* The client sends its build id in the connect data next to the password
  (a key=value line, so later fields fit), so the server can reject early and
  log "client build Y".
* Item and rule definitions are covered by the build id for packaged builds;
  a content hash (`sv_pure`) is out of scope until a modded or pure server
  needs it.

**Tests:** `protocol_test` round-trips the new field; a netsim test with
mismatched builds sees the version disconnect, not a desync.
**Docs:** netcode.md §2 and §4.1.

### O3 — Connect by host name (S)

* `cmd_connect` resolves `host[:port]` with `EnetTransport::resolve` when
  `NetAddress::parse` fails. The lookup blocks: log "resolving play.example.org…"
  first; a thread is not worth it for one lookup (revisit if a playtest
  shows a freeze).
* `connect <host> [password]` sets `password`, so `reconnect` uses it too
  (the cvar is never archived).
* The last server address is saved (`ui_last_server`, archived) so the Join
  screen and `reconnect` survive a restart; the password is not saved.
* A refused or failed connection prints the reason (`wrong password`,
  `server is full`, version, timed out) in the console and, from O4, on the
  menu.

**Tests:** an `enet_test` resolve case already exists; add a client test for
the parse-then-resolve order and the saved address. Render contract: if
`connect` gains an argument, update tests/render/README.md §2.

### O4 — Play Online menu (M)

* Main menu: **Play Online** next to Play Offline. Screen rows: Name (the
  `name` cvar), Server address, Password (shown as `•`), Side
  (`auto`, Covenant, Wardens: sent as a `jointeam` command after the
  first snapshot, from O5), **Connect**, and the last server as a one-click row.
* A new `MenuRowKind::Edit`: Enter or a click starts `text_input_start()`,
  printable characters edit the value, Enter accepts, Esc cancels,
  Backspace deletes; a maximum length per row.
* A connecting overlay: "Connecting to …", then "Loading map…", with
  **Cancel**; on a refusal or timeout the screen shows the reason.
* The pause menu in an online game says **Disconnect** (not "Quit to menu"
  with a local server) and shows the server name.

**Tests:** menu unit tests for the Edit row (keys, length, cancel); a render
test screenshot of the screen (`dev.py test-render --xvfb`); the package
smoke test still opens the main menu. **Docs:** client.md §8 (menus).

### O5 — Choosing a side (M)

* Player command `jointeam <covenant|wardens|auto>` in the whitelist of
  `game/server/sv_player_cmds.cpp`. Allowed before the player's first spawn
  and during warmup (sunder-rules §10); refused during a live round with a
  message. With `mp_bots 1`, a bot on the target side leaves
  (`sv_bots_make_room`) and `sv_bots_balance` refills the other side.
* `mp_humanteam` stays the server default for players who never choose
  (and for Play Offline).
* Online server defaults in the example config: `mp_warmup_time 120`, so
  both players can join before round 1, and `ready` starts the match early
  (casual rules, sunder-rules §10).
* A human on a bot team works today (MVP_PLAN §5.4); two humans on one bot
  team need a check that the director counts both as holds.

**Tests:** player-command tests (allowed, refused mid-round, bot replaced,
balance kept at 5v5); a replay scenario with a `jointeam` during warmup
(`dev.py test-replay`, golden update with `Golden-Update:` reason);
`dev.py test-bots` stays green. **Docs:** sunder-rules.md §10, bots.md §7.

### O6 — Hosting kit (S)

* `content/cfg/coop.cfg`: the example in §7, shipped in `base/` beside
  `server.cfg`.
* `HOSTING.md` in the package (template in `tools/package/`): a cloud server
  (2 vCPU, 2 GB, region between the players), the Linux package or the
  `linux-server` preset, a systemd unit (`-log`, `-stats 60`,
  `Restart=on-failure`), `tmux` for the console until O8, the firewall rule
  (UDP 27500), updating to a new build (both players and the server change
  together, O2 explains a mismatch), home hosting with port forwarding and
  dynamic DNS, and the §2 table.
* `tools/ci/package_smoke.py`: the 60 s server run gains two headless
  clients that connect with the password (and one without, expecting the
  refusal), using `spike_netsim --connect`.
* Measure once against a real cloud server: `spike_netsim --connect host:27500
  --clients 2` for bandwidth and prediction numbers; record them in a status
  report (informational, CLAUDE.md "Performance numbers").

### O7 — GameNetworkingSockets transport (L)

ADR-0008's release transport, pulled forward because O1's password and an
open port need encryption and a challenge.

* **Library:** vcpkg port `gamenetworkingsockets` (1.6.1, BSD-3) **without**
  its default `ice` feature (no P2P yet), with `openssl` and `protobuf`.
  Manifest entry and override in `vcpkg.json`, a `tp_gns` target in
  `third_party/CMakeLists.txt`, its include paths in
  `cmake.third_party_headers` of `tools/ci/arch_rules.json`,
  `third_party/VERSIONS.md`, licences in the package. Static linking on
  Windows (ADR-0020) must work with the release triplets; the sanitizer and
  fuzz triplets need the same flags (ADR-0015).
* **Code:** `engine/net/gns_transport.{h,cpp}` implements `Transport`:
  `listen`, `connect`, `send` (Unreliable → unreliable no-Nagle, Reliable →
  reliable), `poll`, `flush`, `peer_stats`. Unauthenticated identities are
  allowed (`IP_AllowWithoutAuth`): connections are encrypted against
  eavesdropping but the server's identity is not certified; that is
  acceptable without a certificate authority and is recorded in the ADR.
* **Selection:** `net_transport gns|enet` (default `gns`) on the client and
  the server. Both ends must agree: a client on the other transport gets no
  answer, so a connect that times out says "no answer: check the address; is
  the server running the same build?" (packaged builds of one version always
  agree; a timeout later in a game keeps the plain timeout text). The
  dedicated server logs its transport at start. ENet stays for
  tests and LAN until the parity run below.
* **Threads:** GNS runs a service thread: `dev.py test-tsan` with the GNS
  tests; ENet and GNS tests share one parameterised suite.
* **Validation (ADR-0008):** the same Spike C match over ENet and GNS gives
  the same snapshot sizes within header differences; `spike_netsim --matrix`
  passes over GNS.
* **Docs:** net.md (new §2.4), ADR-0008 "validation" note, PROJECT_PLAN §19.1
  table row marked done.

### O8 — rcon (M, optional)

* `rcon_password` (server), `rcon <command>` (client): a reliable
  `kClcRcon` with the password and the command line; the server runs it in
  the console and returns the printed lines in a reliable `kSvcPrint`.
* Only over an encrypted transport (refused on ENet unless the server sets
  `sv_rcon_unsafe 1`, development only); the same rate limit as O1; every
  command logged with the address.
* Useful once the server runs unattended (`map`, `bot_difficulty`,
  `map_restart`, `kick`), so the console no longer needs SSH and tmux.

**Tests:** `netproto` codecs and fuzz corpus for both messages; a server test
(right/wrong password, ENet refusal). **Docs:** netcode.md §4, §5.4.

---

## 6. Hosting options

| Option | Setup | Verdict |
|---|---|---|
| Cloud server (any provider, ~2 vCPU, 2 GB) | Open UDP 27500, systemd, a DNS name | **Recommended.** Same latency for both players if the region is between them; always on |
| Home PC, port forwarded | Router rule UDP 27500 → the PC, dynamic DNS, the PC stays on | Works after O1–O4; the host's upload must carry ~40 KB/s per client (PROJECT_PLAN §3.6) |
| Home PC, no port forwarding | Needs P2P/NAT traversal (GNS `ice` and a signalling service) or a VPN | Not in this plan (D-number from O0) |

---

## 7. Example `coop.cfg` (O6)

```text
hostname        "Coop"
sv_password     "choose-something"
sv_maxplayers   10
mp_team_size    5
mp_bots         1
mp_humanteam    auto          // players pick with the Join screen's Side (O5)
mp_warmup_time  120           // time to join; `ready` starts early
bot_difficulty  1             // applies to bots added after this line
mp_maxrounds    16            // MR8
map ashford_keep
```

---

## 8. Risks

| Risk | Effect | Mitigation |
|---|---|---|
| GNS build (protobuf, OpenSSL) on MSVC static and the sanitizer triplets | O7 takes much longer than planned | O1–O6 do not depend on it; try the vcpkg port on all presets first, before writing the transport |
| Password over ENet in clear text | Someone on the path reads it | §2 says so; O7 removes it; keep a firewall allowlist until then |
| Blocking DNS lookup freezes the client | A short hang on Connect | Logged; thread only if a playtest shows it |
| Two humans and bots on one team confuse the team plan | Bots stand on the humans' holds | O5 test; bots.md follow-up if seen |
| Builds drift between the players | Desyncs instead of a clear message | O2 version check; HOSTING.md update procedure |
| Internet conditions worse than the netsim matrix | Rubber-banding, missed hits | O6 measurement against a real server; netcode tuning cvars already exist |

---

## 9. Acceptance

* Two players on two networks join a cloud server by host name and password
  from the menu, on the same side, with bots, and finish an MR8 match.
* A wrong password, a full server and a different build each show their own
  message.
* With O7: a packet capture shows no readable password or game data; a
  spoofed-address connect attempt gets no game traffic.
* Every milestone meets the Definition of Done (quality.md) on GCC, Clang and
  MSVC, and its report is in docs/status/.
