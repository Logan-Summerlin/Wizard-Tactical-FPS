# Plan: create and join matches from the main menu

**Status:** a proposal, nothing of it is built. It lets players press **Play Online**, see the running matches, join one
with a click or create their own, without typing an address. The machines are those of
[hosting-regions.md](hosting-regions.md); no further one is needed.

## 1. Where we are

| There is | It is missing |
|---|---|
| a **Play Online** button on the main menu; it opens a page for a typed address, a password and a side | a list of matches, and a way to create one |
| `spellstrike_ds`: one process per match, bots that make room for people, a password, sleep while empty | a server that tells anybody it exists, or takes settings for the next match |
| an encrypted transport (GNS), a handshake with a build check, and tests with simulated networks | anything that knows all servers |

A listen server accepts no remote clients, so a match on a player's own PC is not possible today either.

## 2. The idea

A small program, the **lobby**, keeps the list of matches. Game servers report to it, clients ask it. The match itself
runs directly between client and game server, as now.

```text
             1. "I am idle" / "7 of 10, Emberforge"
 game servers ------------------------------------> lobby  (Chicago, one process)
      ^       <------------------------------------   ^
      |              3. "run this match"              |
      |                                               | 2. list / create
      |                4. join and play               |    answer: an address
      +------------------------------------------- client
```

**Creating a match means borrowing an idle server.** The client sends the settings, the lobby picks an idle server in
the region, the server loads the map, and the creator is connected to it. When everybody has left, the server is idle
again. No process is started and no player opens a port on a router.

### Decisions

| Decision | Why | Rejected |
|---|---|---|
| Created matches run on our servers | Works behind every router, hides players' addresses, and nobody has the host's advantage | Hosting on a player's PC: needs a relay or NAT traversal, and the listen server would have to accept strangers. Possible later |
| The lobby speaks our own protocol over `NetConnection` and GNS | Encryption, limits, tests and fuzzing exist. No new library | HTTPS: a TLS and HTTP library in a client that has none |
| The lobby keeps everything in memory | The servers report again within seconds of a restart. No database to run, back up or protect | A database |
| No accounts | Nothing here needs to know who somebody is | Accounts: friends, bans and ranks would need them |
| Only servers at addresses in the lobby's configuration may report | Nobody can list a fake server, and there is no secret to leak. GNS has checked the address | A shared key; an open list of community servers (who answers for them?) |
| Settings are typed fields, never console text | A match name must not be able to run a command on a server | Sending config lines |

## 3. What the player sees

The main menu stays as it is. **Play Online** opens:

```text
                 PLAY ONLINE
   Name                                 Merlin
   Region                 < Chicago   24 ms >
   Quick Play
   Find a Match
   Create a Match
   Join by Address
   Back
```

* **Region** starts with the one with the lowest ping and remembers a choice.
* **Quick Play** joins the public match in the region with the most people and a free place. When there is none, it
  creates one.
* **Join by Address** is today's page, unchanged, and keeps working when the lobby does not.

```text
                 FIND A MATCH
   Region                              < All >
   Merlin's match        Emberforge   7/10   24 ms
   Friday night  [pw]    Ashford Keep 4/10   24 ms
   Newcomers             Mirewood     9/10  118 ms
   Create a Match
   Back
```

The list refreshes every 5 s while the page is open. Only matches with people in them are listed. Order: free place
first, then region by ping, then most people. A match with `[pw]` asks for its password. Empty list: "No matches right
now. Create one, and bots play until others join."

```text
                 CREATE A MATCH
   Match name                  Merlin's match
   Region                 < Chicago   24 ms >
   Map                         < Emberforge >
   Match length                 < Short (MR8) >
   Bot difficulty                    < Normal >
   Archetypes                            < On >
   Password                          Optional
   Create
   Back
```

With a password the match is private: friends find it by name and type the password. Without one, anybody can join and
Quick Play fills it.

| What goes wrong | What the player reads |
|---|---|
| the lobby does not answer within 5 s | "The match list is not available. You can still join by address." |
| no idle server in the region | "All servers in Chicago are busy. Try another region or join a match." |
| the match filled up meanwhile | "This match is full." and the list again; Quick Play tries the next one |
| another build | "Your version is out of date", with both build ids |

## 4. How it works

### Parts

| Part | Code | Job |
|---|---|---|
| Messages | `game/shared/lobby_protocol.{h,cpp}` (new) | encode and decode, every length and range checked. Own version number `kNetLobbyProtocol` |
| Lobby logic | `game/lobby/lobby.{h,cpp}` (new module) | the table of servers, choice of a server, limits. No sockets or clock inside: time is an argument, so tests are exact |
| Lobby program | `apps/spellstrike_lobby/main.cpp` (new) | the transport, the configuration, the log |
| Server side | `game/server/sv_lobby.{h,cpp}` (new) | reports the state, applies the settings of a match, returns to idle |
| Client side | `game/client_net/cl_lobby.{h,cpp}` (new) | list, create, pings. No rendering, so headless tests can use it |
| Menu | `game/client/cl_menu_online.cpp` (new), `cl_menu.{h,cpp}`, `cl_menu_draw.cpp` | the three pages; `cl_menu.cpp` has 762 lines already |

`tools/ci/check_arch.py` gets entries for `game/lobby` and `apps/spellstrike_lobby`, and `tests/unit` may include
`game/lobby`.

### Messages

All are reliable. The build id travels in the handshake, as for the game; the lobby shows a client only servers of its
own build, so two builds can run side by side during an update.

| From → to | Message | Content |
|---|---|---|
| server → lobby | `Status`, on every change and every 10 s | port, region, state, match id, name, map, people, places, has a password |
| lobby → server | `Configure` | match id and the settings |
| client → lobby | `List` | region or all |
| lobby → client | `Matches` | at most 30 entries; for each region its title, whether a server is idle, and an address to ping |
| client → lobby | `Create` | region and the settings |
| lobby → client | `Created` / `Refused` | an address / a reason |

The lobby takes a server's IP address from its connection and only the port from `Status`.

### States of a server

```text
            Configure               map loaded
   Idle ------------------> Starting ----------> Open
    ^                                              |
    +----------------------------------------------+
          nobody connected for 60 s: defaults again
```

* The server is the authority on its own state; the lobby only remembers what it was told.
* After `Configure` the lobby treats a server as taken until its `Status` has the match id. After 10 s without one it
  tries one other server, then answers `Refused`.
* A server with people on it refuses `Configure`, for example when somebody joined by address in the meantime.
* A server not heard of for 30 s leaves the list.
* **Trap:** `ServerSleep` restarts the match when the last player leaves, but a server whose creator never arrives is
  asleep already and would keep its settings. `sv_lobby` needs its own 60 s timer.
* A sleeping world stands still, so the warmup starts when the creator arrives. Created matches have 120 s of it, and
  `ready` ends it early.

### Applying the settings

Each field sets one existing cvar: `hostname`, `sv_password`, `mp_maxrounds`, `bot_difficulty`, `mp_archetypes`; then
the map is loaded. The server checks each again: the map must be in `maps.gdf` and built, the length 16 or 24, the name
at most 31 printable characters. The values of the server's own configuration are kept and restored when it turns idle.
After the first match the maps go on with `sv_mapcycle`.

### Pings

A GNS connection knows its round trip as soon as it stands. The client connects to one server of each region, one region
after the other, reads `NetPeerStats::rtt_ms` and disconnects without a handshake.

**An unfinished handshake occupies one of the server's client slots for up to 3 s** (`poll_transport` in `sv_net.cpp`).
So the lobby names the *emptiest* server of a region as the one to ping, and the client closes the connection at once.

### Limits

The lobby is public, so it treats every client as hostile:

* one match being created and five created in ten minutes for each address; 2 messages a second; 4 connections;
* a client connection without a request for 60 s is closed;
* names are reduced to printable ASCII by the decoder, and drawn as plain text;
* a password goes through the lobby encrypted, is not kept and not logged. As in the game, GNS proves no identity: do
  not promise more than keeping strangers out of a match.

## 5. Steps

Each step is one pull request that leaves the game working. Size is relative.

### Step 0: prove the ground (small, no code)

Set up Chicago as in [hosting-regions.md](hosting-regions.md) and play a full match from two homes with today's page.
The roadmap lists play on a public host and with the packaged Windows build as untested. Everything below relies on it.

**Done when** ten people on different networks finished a match.

### Step 1: the lobby, and servers that report (large)

1. `lobby_protocol` with round-trip tests and a fuzz target beside `netproto_fuzz.cpp`.
2. `Lobby`: register, update, expire, list, filter by build.
3. `spellstrike_lobby`: `-port` (27500), `-config`, a log line for each change. The configuration is a GDF file with
   the regions, their titles and the addresses of their servers.
4. `sv_lobby`: cvars `sv_lobby` (address, empty = off) and `sv_region`. It is polled also while the server sleeps. A
   lost lobby never disturbs a match; the server tries again every 10 s.
5. Package the program for Linux (`tools/package.py`, `EXECUTABLES` in `release.yml`).

**Done when** a test with a lobby and three servers over the loopback transport shows the right list after joining,
leaving, a server's timeout and a restart of the lobby, and a server from another address is refused.

### Step 2: find and join (large)

1. `cl_lobby` and the cvar `cl_lobby` (the address of the lobby).
2. The pages Play Online and Find a Match. Today's page moves to a screen `address`.
3. A new kind of row: text on the left, columns on the right, Enter runs it. `Value` rows draw `<  >` and `Text` rows
   cannot be selected.
4. `menu_network` opens the Online screen and sets the cursor by number. It has to show progress and errors on
   whichever online page started the connection.
5. Commands `lobby_list` and `lobby_join <number>`, because every menu action is also a command.
6. Move the render case `online_join` to `menu_open address`, and add one for each new page with a fixed list instead of
   a network.

**Done when** two clients on different networks meet in a match without typing an address, and with the lobby stopped
the page says so and Join by Address works.

### Step 3: create a match (medium)

1. `Create`, `Configure`, the choice of a server and the limits of section 4.
2. `sv_lobby` applies, checks and restores the settings, with the 60 s timer.
3. The page Create a Match. Map, length, difficulty and archetypes already exist on Play Offline: share those rows
   instead of copying them, but store the choices in cvars of their own.
4. The command `lobby_create`.

**Done when** tests show: two clients creating at the same moment get two servers; the last idle server is given away
once; a creator who never comes frees the server; a name with quotes, `;` or line breaks stays a name; a busy server
refuses; the password is needed to join and appears in no log.

### Step 4: Quick Play (small)

Choose from the list, join, and on "full" try the next match once; create a public one when there is none. Command
`quickplay`.

**Done when** ten clients pressing it one after another end up in one match.

### Step 5: all regions (small)

1. Run the lobby on the Chicago machine as a systemd service on UDP 27500; the game servers there begin at 27501.
2. Set `sv_lobby` and `sv_region` in every region's `public.cfg`; remove the numbered servers from public posts.
3. Load test: 50 servers reporting and 500 clients listing every 5 s.

**Done when** the load test passes with the lobby below 5% of a core, and a restart of the lobby during play disturbs no
match.

### In every step

The checks of [testing.md](testing.md): lint, tests, sanitizers; `test-render` for the menus, `test-net` and `test-fuzz`
for messages. Update [netcode](netcode.md), [client](client.md), [HOSTING.md](../tools/package/HOSTING.md) and
[decisions](decisions.md) with what was built, and delete this plan when its last step is done.

## 6. Risks

| Risk | Answer |
|---|---|
| The lobby is down: nobody finds a match | Running matches do not notice, Join by Address works, systemd restarts it, the list is back in seconds |
| Few players: an empty list | Bots fill matches, Quick Play gathers people in one match instead of spreading them |
| Somebody reserves all servers | Limits per address; a match without people ends after 60 s. A determined attacker with many addresses can still do it |
| Resolving the lobby's name blocks the frame, as Connect does today | Accepted at first: it happens once, in a menu. If it is felt, resolve on a thread of the platform layer |
| Offensive names, players who spoil a match | Not solved here: without accounts a ban does not hold. A password keeps a match among friends |

## 7. Not in this plan

Hosting on a player's PC, community servers in the list, accounts, friends, ranks, skill-based matching, parties, chat
in the lobby, and kicking by the creator of a match.

## 8. To decide

| Question | Needed by | Suggestion |
|---|---|---|
| Which domain? The client ships with the lobby's name | step 2 | one name for the lobby, as `lobby.<domain>`, so the machine can change |
| May anybody create a match? | step 3 | yes, within the limits |
| Is a new match public or private at first? | step 3 | public: a small game needs full matches |
| Should players also host on their own PCs? | after step 5 | only if our servers become too expensive or people ask for it |
