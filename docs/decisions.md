# Decisions

Choices that are settled and not obvious from the code, with the reason. Change one deliberately: update this file in
the same commit.

## Engine and tools

| Decision | Why |
|---|---|
| Our own engine, from permissive libraries where they fit; the engine is closed source, map and content formats are open to modders | Control over look, feel and netcode at 2 GB of RAM |
| C++20 without exceptions, RTTI or per-frame allocation in runtime code; tools may use everything | Predictable frame time and memory |
| The engine names no game; `examples/sandbox` links only the engine | Proves on every build that the boundary holds |
| Nothing is added before its first use | Unused options cost as much upkeep as used ones |
| SDL3 for the platform layer with its GPU, render, audio and camera parts disabled | One implementation of each thing |
| sokol_gfx on GL 4.1 core and D3D11, chosen at build time | Small and debuggable. GL 4.1 because sokol no longer supports 3.3; no supported GPU is lost |
| miniaudio for the device only, with our own mixer | Voice priorities, occlusion and a callback that never locks |
| vcpkg in manifest mode, every version pinned, overlay ports for what the registry lacks; triplets carry sanitizer flags | Third-party code is instrumented like ours and never changes silently |
| GPL programs (ericw-tools, TrenchBroom) run as separate processes | They are never linked |
| ericw-tools compiles maps; `grimc` drives it and converts the result. No compiler of our own | It is good enough. Reconsider if a full compile takes over 10 minutes or a needed feature cannot be made |
| Own binary formats; a reader accepts exactly one version, except that of demos | Simple, fast loading; content is rebuilt, never migrated. A recording cannot be made again: the replay goldens have version 1 |
| Release builds link the C and C++ runtimes statically | A playtester extracts an archive and starts it |
| A dedicated server frees what only a picture of the map needs once it is loaded | Two thirds of a map. Fifteen matches on a machine with 1 GB need 160 instead of 290 MB |
| Memory limits: 640 MB process, 64 MB map data, 45 MB per map | PCs with 2 GB. A listen server and its client share one copy, and two maps are never in memory at once |

## Simulation and network

| Decision | Why |
|---|---|
| 64 Hz fixed tick with sub-tick cast times | 1/64 s is exact in binary; casts feel independent of the tick |
| Authoritative server, delta snapshots, prediction, lag compensation by kind of spell | Fair hits at normal latencies, nothing decided by a client |
| Rewind has two limits: 0.2 s in the open, 0.1 s for a target who has reached cover | One limit of 0.2 s killed people 0.2 s after they had passed a corner. 0.25 s in the open would let a ping of 200 ms hit moving heads; the game is for less than 60 ms, so the one with the high ping bears it |
| A command names the moment its player saw to 1/256 of a tick, not a number of interpolation ticks | Up to a tick of error is a head's width at running speed |
| No rewind and no head start for projectiles; the caster sees their own at once | The target must be able to dodge what they see |
| One interpolation delay of two ticks, not one that adapts | Measured to 30 ms of jitter and 5% loss: at most one picture in a thousand froze. More delay would show enemies later to everyone |
| Two casts of one tick both count | Else the slot number would decide a duel |
| Everything goes through the netcode, also offline | One client code path, exercised by every game |
| GameNetworkingSockets by default, ENet for private tests | Encryption and address checks without writing them |
| Demos record inputs, not states | Small, and every demo is a determinism test |
| Replay goldens are state dumps compared **within tolerances**; bit-exact goldens were rejected | One golden must hold on GCC, Clang and MSVC, whose maths libraries and code generation differ legitimately. The tolerances lie below what the network can transmit |
| Demos and joining clients identify a map by a hash of the simulation data, not of the file | The external light compiler is not deterministic, so a rebuilt map has another checksum; an edited map must not pass |
| Every match can be recorded and the last ones are kept | A bug report with the demo can be replayed; one minute costs about 1 MB |
| An automatic recording hashes the world once a second, `record` and the goldens every tick | The hash of every tick took a sixth or more of a full server's processor time. A replay runs every tick either way, and a difference stays in the world until the next hash |
| Cheats are met on the server: it simulates everything and tells a client only what its player may know. No scanner on the player's PC | A client can always be changed; what it never receives it cannot show |
| Two signs of a program in a player's aim kick them at once, without a review and without a ban | Watching recordings takes more time than a host has. A kick by mistake costs one match, a ban would cost the player |
| Enemies behind walls are not sent, with a margin for latency; four in five pairs the PVS lets through have a wall between them | The PVS alone left most of a wall hack working. Rays cost 0.1 to 0.2 ms a tick for ten players |
| Every dedicated match has a secret seed | Spread follows from seed, player and command number; a public seed let a client compute it before casting |
| A leaver's gold stays with the team | Start money for everyone who joins was gold for leaving; an account to remember players by does not exist |
| Decoration is not sent; the client reads it from the map | More than half of the traffic was things that never change |
| Prediction errors from bodies touching are accepted | The client cannot know the other player's commands; smoothing hides them |

## Game

| Decision | Why |
|---|---|
| Spells are data composed from C++ primitives; no scripting in the tick | Fast, deterministic, and balance needs no build |
| Press to cast, no automatic fire; held channels are the one exception | Playtest: automatic wands were too fast and dull |
| Stop, then cast: no accuracy on the move | A tactical shooter, not an arena shooter |
| `sv_bhop_cap` 1.20 and a landing penalty | Hopping is a way to travel, not to fight |
| Walking up slow states uses `sv_accelerate_min_speed` | Without it friction traps crouched and slowed players below their target speed |
| Archetypes on top of a shared arsenal, with a Classic rule set | Identity without deciding duels; leagues can switch it off |
| A win lowers the loss bonus by one step | One stolen round must not ruin a losing team |
| Enemy damage interrupts plant and Seal; a Seal keeps its half-way mark | Interrupting is counterplay; the mark keeps retakes possible |
| Friendly fire 33% direct, 50% area | Teammates matter, accidents do not decide rounds |
| Barriers snap to the world axes | Collision, hit tests and prediction need no rotated boxes |
| Compact maps: rushing teams meet after 7 to 10 s, sites within 12 to 18 s | Playtest: larger maps were empty |
| Maps have no props: only cover, piers, architecture and light, each with a job; `map_report.py` fails on small solid things | Playtest: furniture that blocks movement is neither fun nor competitive |
| All cover of a map is one plain block, 40 or 96 high, with a bright line along its edge | Read at a glance, the same in every fight |
| The test maps follow the design of the shipped ones and pass the same rules; there is one set of map rules | A test on a kind of map the game no longer has proves nothing about the game |
| Fire hangs on walls: amber torches lead to A, blue ones to B | Light that is out of the way and tells players where they are |
| Teams differ by value (light against dark), characters have a light floor | Readable for everyone, in every room |
| One hit box table for all characters | Looks never change what can be hit |
| Characters may have 26,500 triangles at LOD 0, items 34,000 in the own hands; Classic and Low never draw a character's LOD 0 | Curved hair, cloth and ornaments are what makes a drawn figure; the next level has a fifth of that and takes over below 12% of the screen's height, 530 to 610 units away. 20% (about 335 units) was tried and rejected: the lost detail shows in ordinary fights |
| The look is hand-drawn anime: characters and weapons cel-shaded with ink lines, the world painted like a film background | The players' wish. Flat figures on painted walls are also the most readable pair |
| Every item has its own model in third person, not one per class | Players read what an enemy carries |

## Content and process

| Decision | Why |
|---|---|
| Art, sounds, voices and maps are generated by Python (`tools/content_gen`) | Placeholder content that is original, consistent and easy to change in bulk |
| Generated maps are not committed; the layout scripts are the source | One source of truth |
| World textures at 4 texels per unit, palette PNGs of 128 colours, about a hundred per map | Sharp at arm's length on 1080p; 128 MB for `content/`, 64 MB of world textures in memory |
| Characters and items with a 1024 × 1024 colour and light picture each, 96 MB of models in memory | Ink lines and drawn faces stay sharp when they fill the screen; the whole client stays near 400 of its 640 MB |
| Generated textures, models and sounds are committed | Generating them takes minutes and needs numpy and Pillow |
| Map entities are declared once and the editor file is generated | Editor, tools and game cannot drift apart |
| Performance limits are judged on real minimum-spec hardware | CI has no GPU; memory, which does not depend on speed, is checked in CI |
