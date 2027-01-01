# Work on the engine audit

What was done about [engine-audit.md](engine-audit.md) in December 2026, on the branch `claude/optimistic-goldberg-hehzh4`,
and what is still open. The audit describes the state before; this document describes the work and its result.

| | |
|---|---|
| Bugs | all 60 fixed |
| Optimization proposals | 11 of 15 done, 1 done in part and otherwise rejected, 1 done but for two rows, 2 open |
| Architecture changes, tools, testing gaps | done, but for two small points ([what is open](#6-what-is-open)) |
| Tests | 759 → 816 test cases, and new checks for content builds, servers, network and memory |
| Never run | the game on Windows, Direct3D 11, Wayland, a real graphics card, a sound card, play between two machines |

1. [Results](#1-results)
2. [Bugs](#2-bugs)
3. [Optimizations](#3-optimizations)
4. [Architecture, tools and tests](#4-architecture-tools-and-tests)
5. [P10, the simpler characters: tried and rejected](#5-p10-the-simpler-characters-tried-and-rejected)
6. [What is open](#6-what-is-open)
7. [Decisions to confirm](#7-decisions-to-confirm)
8. [How it was checked](#8-how-it-was-checked)

## 1. Results

Before is commit `8a361e1`. Unless noted, both versions were measured one after the other on the same Linux machine with
4 cores. These are measurements on a virtual machine: compare the ratios, not the milliseconds.

| | Before | After |
|---|---|---|
| Server tick, 10 network clients, Ashford Keep, 100 ms round trip | 1.65 ms | 0.35 ms |
| Server tick, 10 network clients, Mirewood Abbey, 200 ms | 2.02 ms | 0.37 ms |
| Traffic to each client, Mirewood Abbey, 200 ms | 36.1 KB/s | 14.8 KB/s |
| Traffic to each client, Ashford Keep, 100 ms | 13.6 KB/s | 13.6 KB/s |
| Server map load, Ashford Keep | 358 to 410 ms | 43 to 66 ms |
| Instructions per headless tick, ten bots (P15 alone) | 1.48 million | 1.33 million |
| Idle server (before: from the audit) | 9 to 12% of a core | about 0.4% |
| Animated light uploaded per frame with work (P11) | 163.5 KB | 54.1 KB |
| Memory for one map | 26 MB, held twice in a local game | 45 MB, held once |
| Client memory at the peak, ten players (before: from the audit) | 409 MB | 405 MB, with every model loaded in advance |

The frame rate on real hardware is not in this table because it was never measured.

## 2. Bugs

The numbers are those of the audit. "–" means that no automatic test covers the fix.

**Serious**

| | What was wrong | What was done | Test |
|---|---|---|---|
| S1 | Kills and hits vanished on busy ticks | Events have a rank; the important ones always go, no tick is held back | `netsim`, `netproto` |
| S2 | The buy menu left the attack stuck on | It takes key presses only, never a release | `client_game` |
| S3 | Crouching cancelled a plant or Seal | The distance is measured at the feet | `spells` |
| S4 | Kit carried over into a new match | A match starts with the same reset as a half | `spells`, `bots` |
| S5 | Shadows showed players behind walls | The shadow ends at the first wall or ledge | render case `mv_shadow_wall` |
| S6 | One player could delete the Rift Seed | A full floor gives up its oldest item, never the seed | `spells` |
| S7 | Clients were told about unseen enemies | No silent steps, no place of an unseen kill, gold for the own team only | `netsim`, `netproto` |
| S8 | A crash left no log and no demo | The log is written every frame and the last one kept, the call stack is added, demos are on the disk to the last second | `core`, `game`; the Windows dump – |
| S9 | Spell walls had the wrong model in a second match | The client forgets everything about a world when it leaves it | – |
| S10 | Blasts went through Barriers and Ice Walls | One question for sight, `GameWorld::path_clear`, which knows them | `spells` |
| S11 | Ghost players after `map_restart` | The network keeps the name as the world spells it | `netsim` |
| S12 | The prediction gate missed real errors | An error counts once, with its whole size | `netsim` |
| S13 | Slows and zoom were not predicted | Server and client share the rules of a player's step | `netsim`, `spells` |
| S14 | Three audio functions were never called | Walls muffle sound, focus and menu music work | – |

**Medium**

| | What was wrong | What was done | Test |
|---|---|---|---|
| M1 | Projectiles broke after 72.8 hours on one map | Cast times have 64 bits | `spells` |
| M2 | `map_restart` ruined a running recording | The recording ends first | `game` |
| M3 | A typo in `map` ended the match | The map is looked for before the old one goes | `game` |
| M4 | The fourth Snare Glyph used freed data | The component is fetched again | `spells` |
| M5 | Dropping a recharging focus locked the wand | An item change clears the cast state | `spells` |
| M6 | A dead player could finish a Seal | The round rules run last in the tick | `spells` |
| M7 | The fifth player had no archetype | Three of each per team | `bots` |
| M8 | The archetype choice was sent once per process | Once per world | `client_game` |
| M9, M10 | Ambient loops never came back and ignored the map's settings | The client plays them from the map, within their radius | `client_game` |
| M11 | Broken barricades stayed broken | Each round restores them | `spells` |
| M12 | Bots did not fetch the dropped seed | One bot keeps the job, chosen by path | `bots` |
| M13 | A sound blurred an enemy in sight | Sight wins | `bots` |
| M14 | Bots started hopeless Seals | They count the way and what is left of the Seal | `bots` |
| M15 | Walking was audible while turning | With the walk key it is silent | `pmove` |
| M16 | TrenchBroom builds had no navmesh | The profiles name project and schema | `test_configs.py` |
| M17, M18 | Stale maps were kept, and a deleted layout stopped every build | Outputs remember their command and inputs; orphans are deleted | `test_build_content.py` |
| M19 | Checks passed without checking | `validate` builds first and skips nothing; the soak plays Sunder | the checks themselves |
| M20 | Low and Classic did not shrink textures | `r_max_texture_size` exists; a preset row without a setting is an error in the log | – |
| M21, M24 | The map checksum missed edits, and demos failed on a relit map | Both use a hash of what the simulation reads | `bsp`, `netsim` |
| M22 | A frozen client kept walking and firing | It stands still after 16 ticks without a command | `netsim` |
| M23 | Slots were taken before the password | Four open handshakes per address, 3 s each | `netsim` |

**Low**

| | What was done | Test |
|---|---|---|
| L1 | A timedemo that is quit restores its settings | smoke `timedemo_quit` |
| L2 | BURNING stands above the gold | – |
| L3, L4 | Music fades out; corpses lie still when seen again | `client_audio`, `client_game` |
| L5 | The two chat keys without a command are gone | `test_configs.py` |
| L6 | Closing the console leaves a menu's text field working | – |
| L7 to L9 | `bot_goto` and `bot_use` work in Sunder; bots learn of a plant by sight or sound; wandering bots turn after a restart | `bots`, `game` |
| L10 to L12 | One warning instead of one per tick; a wrong map name ends the server with an error; a server in the background does not stop at the terminal | `game`, smoke `server_no_map`, `server_job` |
| L13, L19 | Closing the Windows console waits for the demo; file names with umlauts work on Windows | – |
| L14 | Hash and state dump cover every component | `replay` |
| L15 to L17 | A sold ward gives back the old one; nobody spawns with the enemy; glyphs fall to the floor | `spells` |
| L18 | Settings with a range refuse text | `core` |
| L20 to L22 | Clicks on scaled Wayland displays; a lost D3D11 device ends with a message; a key that changes with the layout is released | – |

**A mistake in these fixes, found while writing this document.** The first version of L16 also kept players *without* a
team away from the spawn points of the teams. In a sandbox game everybody then stood around the one neutral point, saw
everybody else, and the traffic doubled. Sunder was not affected. It is fixed and has a test (`game`). The network gate had
not noticed, because it only knows a limit (40 KB/s), not the usual value.

**Another one, found by CI on Windows.** The first version of L19 opened files for one program only, so nobody could read
the log or copy the demo of a running server there. They are shared again.

## 3. Optimizations

| Proposal | State |
|---|---|
| P1 decoration is not sent | done |
| P2 clusters of an entity are remembered | done |
| P3 unchanged entities by one comparison | done |
| P4 faces sorted by plane at map load | done |
| P5 far players rejected before the exact trace | done; a million random moves give the same bits |
| P6 two smaller server costs | done |
| P7 the server sleeps instead of spinning | done; never run on Windows |
| P8 one queued frame on Direct3D 11 | **open** |
| P9 weapons and characters load with the map | done; needed 16-bit model indices to stay in the memory budget |
| P10 fewer character triangles | step 1 done: characters behind walls are not drawn, which changes no picture. Step 2 **rejected** (section 5) |
| P11 visible flickering light first | done |
| P12 remember which faces a light reaches | done; 53 to 81% of the traces belong to lights that stand still |
| P13 sounds at their own sample rate | **open** |
| P14 ambient loops on the client | done |
| P15 smaller proposals | done: scoreboard strings, spotting, entity scan, bot detours, two graphics cards, SSE box test. **Open:** near walls first, compressed skies |

## 4. Architecture, tools and tests

**Architecture.** One table of [what resets when](architecture.md#what-resets-when); one player step for server and client;
one question for sight; one list of entity components; maps known by what the simulation reads; map rotation, hibernation
and exit codes for servers; one copy of a map in a local game.

**In the running game**

| New | Use |
|---|---|
| `cl_debug "<views>"` | draws hit boxes, lag compensation, shots, triggers, the navmesh and the bots' goals, and describes the entity under the crosshair |
| `pause`, `step`, `timescale`, `demo_jump` | hold, single-step and slow down the world; move in a demo |
| `-dev` | reloads effects, sprites, materials, held items, sounds and textures while the game runs |
| `r_speeds 2`, `gpu_ms_avg` | time on the graphics card per group of stages |
| `sv_autorecord`, `sv_mapcycle`, `sv_hibernate` | record every match, change maps, rest without players ([hosting](../tools/package/HOSTING.md)) |
| Tracy zones | 17 functions, in the `linux-profile` build |

**Building and testing.** `build_content.py` knows what changed and has `--watch`. `dev.py test-net` runs the network gate
on two shipped maps. The smoke test also changes between two maps, looks at every item, and starts servers the wrong way.
New tests fight with the real items over a bad line, play the same match again after another map, and compare the fast
traces with the plain ones. A release waits for the tests and keeps the symbols of its programs.

`lab_movement` keeps its full light, against the audit's suggestion: it became clearly darker without it. `spike_d`
compiles fast.

## 5. P10, the simpler characters: tried and rejected

A character changes to its simpler model by its height on the screen: at 12%, which is 530 to 610 units away with the
default field of view. The proposal was 20%, about 320 to 365 units. It was tried with temporary copies of the models and
judged by pictures on Ashford Keep at 350, 450 and 550 units, and by pictures of how far that is on three maps.

* It saves much: five characters at 380 units go from about 250,000 to about 40,000 triangles.
* It shows: buttons, cords and lacing disappear. 350 units is 9 m, a normal fighting distance in one room.
* On Low it would have been bad: that preset already draws one level less, and would have shown the crudest model from 335
  units on.

**The owner rejected it, and nothing of it is in the repository.** All character models keep 12%; the test copies are
deleted. [decisions.md](decisions.md) has the reason. Step 1 stays: it only skips characters that a wall hides.

## 6. What is open

**A bug.** On the Low preset the round shadow under a character is far too big: about 145 units across for a body 32
units wide. It can show round a corner. The disc is made from the bounds of all animations (`c.radius` in
`engine/render/model.cpp`, `kBlobScale` in `shadow.cpp`). It is older than this work. Do this first.

**Optimizations**

| | What it gives | What is missing |
|---|---|---|
| P8 one queued frame on Direct3D 11 | up to about 33 ms less delay between mouse and picture at 60 Hz; no frames | measure delay and frame rate on a Windows PC, best the Intel HD 520 |
| P15 near walls first | 14 to 17% fewer shaded pixels; the only one that might give frames | write it, then measure on a real graphics card: more texture changes could cost more |
| P15 compressed skies | about 7 MB of graphics memory | somebody looks for bands in the gradients |
| P13 sounds at their own sample rate | about 13 MB of memory | somebody listens to both versions |

None promises a much higher frame rate, and memory is not short. Measure on the weakest PC first (`r_speeds 2`).

**Tools.** TrenchBroom cannot start the game at its camera. A profile that compiles fast and starts at the player start
would be a small step.

**Network gate.** A limit alone missed a doubling of the traffic (section 2). Done since: `test-net` compares the traffic
of a bot match with its usual value.

**Never tried**

* the game on Windows: Direct3D 11, crash dumps, console, sleep between ticks. CI builds it with MSVC and runs the tests
  without a window there;
* a real graphics card, so also the target of 60 FPS on an Intel HD 520 with 2 GB;
* a sound card, Wayland, a laptop with two graphics cards;
* two machines playing over a network;
* the release workflow, which runs on a tag only.

There is no pull request yet.

## 7. Decisions to confirm

These fixes needed a decision about the game. Say so if one is not wanted.

| | Decided |
|---|---|
| S10 | Barriers and Ice Walls stop blasts, as they stop chains and streams |
| M11 | what was broken stands again in every round |
| M7 | three players of a team may share an archetype |
| L5 | no chat; its keys are free |
| L16 | a sixth player of a side gets a place beside a teammate's |
| Servers | `server.cfg` and `coop.cfg` record the last five matches and rest after 60 s without a player |

## 8. How it was checked

| Check | Result | On the final code |
|---|---|---|
| GCC 13, all 52 test suites | pass | yes |
| Replays, also on real maps | no difference | yes |
| Network gate on Ashford Keep and Frostmere Harbor | pass | yes |
| Lint: format, architecture, clang-tidy, Windows syntax | pass | yes |
| Bot matches | pass, no side over 65% | yes |
| Clang 18, 52 suites | pass | before the last fixes |
| Address and undefined behaviour sanitizer, 52 suites | pass | before the last fixes |
| ThreadSanitizer | no race | before the spawn fix |
| Fuzzing, 29 targets, 20 s each | pass | before the spawn fix |
| Content, entities and map rules | pass | before the spawn fix |
| Smoke (19 steps), memory on 5 maps, soak of 3 minutes | pass, 405 MB at most | before the spawn fix |
| 65 picture comparisons | 63 pass; the 2 of `lab_movement` failed because of the quick compile, and pass since it was taken back | before the spawn fix |

The replay references were recorded again for the bug fixes; the commits `d1fe18b` and `a36e98f` give the reasons.

**Commits**

| | |
|---|---|
| `d1fe18b` | network, prediction and rules; P1 to P6 |
| `a36e98f` | crash evidence, server lifetime, bots, client |
| `f6fd533` | renderer, content build, release |
| `bf1b729` | debug views, live reload, demo control, graphics card times, P12, P15 |
| `6153094` | tests, documents |
| `a285b38` | full light for `lab_movement`, crash test under sanitizers |
| `d5c7702` | P10 step 2 rejected |
| the commit of this document | spawn points for players without a team |
