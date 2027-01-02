# SPELLSTRIKE

A 5v5, round-based tactical FPS in which the guns are spells, on our own C++20 engine, *Grimoire*. Two teams, the
attacking Ashen Covenant and the defending Lantern Wardens, fight over two sites in the manner of Counter-Strike: buy,
push, plant, defuse. The movement comes from GoldSrc and Quake, the look from Half-Life, Quake II and Halo, and it is
meant to run at 60 FPS on a PC with 2 GB of RAM and integrated graphics.

**Status:** pre-alpha. Full matches against bots or privately online, on five maps, with 13 weapons, nine utilities, two
archetypes and ten characters. Art, sounds and voices are generated placeholders. What is open is in the
[roadmap](docs/roadmap.md).

## Quick start

Ubuntu 24.04 (other systems and details: [BUILDING.md](BUILDING.md)):

```bash
python3 tools/setup_env.py                    # packages, tools, libraries; once
cmake --preset linux-gcc
cmake --build --preset linux-gcc -j 4
ctest --preset linux-gcc -j 4
python3 tools/build_content.py --bin build/linux-gcc/bin --out build/linux-gcc/base -j 4
build/linux-gcc/bin/spellstrike               # main menu; +map gb_box starts on a test map
```

To play without building, get a [playtest release](PLAYTESTING.md).

## Documentation

| I want to | Read |
|---|---|
| find my way in the code | [docs/architecture.md](docs/architecture.md), then the header of the module |
| write code that gets accepted | [docs/coding-guide.md](docs/coding-guide.md), [docs/testing.md](docs/testing.md) |
| know the rules, spells and movement | [docs/gameplay.md](docs/gameplay.md) |
| build or change a map | [docs/maps.md](docs/maps.md) |
| add textures, models, sounds, items | [docs/content.md](docs/content.md) |
| look at the maps, weapons and characters and suggest edits | [docs/review.md](docs/review.md) |
| work on network, bots, renderer or client | [netcode](docs/netcode.md), [bots](docs/bots.md), [rendering](docs/rendering.md), [client](docs/client.md) |
| know what stops cheats, or review a match | [docs/fair-play.md](docs/fair-play.md) |
| know why something is as it is | [docs/decisions.md](docs/decisions.md) |
| see the known bugs and optimization proposals | [docs/engine-audit.md](docs/engine-audit.md), an audit of commit `8a361e1`; [what was done about it and what is open](docs/engine-audit-work.md) |
| host a server | [tools/package/HOSTING.md](tools/package/HOSTING.md) |
| host for several regions: machines, cost, setup | [docs/hosting-regions.md](docs/hosting-regions.md) |
| see how players will create and find matches | [docs/online-play-plan.md](docs/online-play-plan.md), a plan |
| run 30 matches on two small servers: what it costs, what made room for it and what is left to do | [docs/server-density-plan.md](docs/server-density-plan.md), a plan, built except for the steps on rented machines |
| see where the network traffic goes and what could still save some | [docs/network-traffic-plan.md](docs/network-traffic-plan.md), a plan, partly built |
| start another game on the engine | [examples/sandbox](examples/sandbox/README.md) |

## Repository

| Directory | Contents |
|---|---|
| `engine/` | Grimoire: core, files, maps, collision, rendering, audio, network, navigation. Knows nothing about the game |
| `game/` | the game: `shared` simulation, `server`, `client`, `client_net` |
| `apps/` | the client, the dedicated server, `modelview`, `spike_netsim` |
| `content/` | sources of everything the game loads |
| `music/` | [music demos](music/demos/README.md) in progress; the game does not load them |
| `shaders/` | GLSL sources |
| `tools/` | content compilers, the content generator, developer and CI scripts |
| `tests/` | unit, golden, render and fuzz tests |
| `editor/` | the TrenchBroom configuration |

Third-party code is listed in [third_party/VERSIONS.md](third_party/VERSIONS.md) and
[third_party/LICENSES.md](third_party/LICENSES.md).
