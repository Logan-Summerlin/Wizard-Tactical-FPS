# Wizard-Tactical-FPS

**SPELLSTRIKE** (working title): a 5v5, round-based, medieval-fantasy tactical FPS in the vein of Counter-Strike, Valorant and Call of Duty's Search and Destroy, where the guns are spells. Wizards, warlocks, mages and necromancers fight with fireballs, lightning, frost and summoned minions, with knights' blades and archers' bows as auxiliary weapons.

- **Look:** rendering inspired by Counter-Strike 1.6, Half-Life, Quake II and Halo: Combat Evolved (BSP worlds, radiosity lightmaps, light styles, colored dynamic lights, sprite effects).
- **Movement:** GoldSrc and Quake heritage (air strafing, strafe-jumping, crouch-jumping), tempered by tactical accuracy rules.
- **Engine:** custom C++20 engine ("Grimoire"), targeting 60 FPS on 2 GB RAM machines with integrated graphics. Grimoire is growing into a general-purpose engine with SPELLSTRIKE as its first consumer ([ADR-0016](docs/adr/ADR-0016-general-purpose-engine.md), [roadmap](docs/design/engine-generalization.md)); [`examples/sandbox`](examples/sandbox/README.md) is a second, engine-only game.

📄 **Read the full project plan: [docs/PROJECT_PLAN.md](docs/PROJECT_PLAN.md)**

## Status

Phase 0 ("Spikes") engineering and Phase 1 ("First Light") are implemented:
the Grimoire engine core, renderer, audio, collision, movement, netcode, the
dedicated server and a playable sandbox client (`apps/spellstrike`: listen
server with prediction, HUD, Fireball and Stormcaller, bots, demos and
`timedemo`). Gate measurements on the hardware lab are still to come. The
newest report is in [docs/status/](docs/status/).

## Building

See **[BUILDING.md](BUILDING.md)** (requirements, presets, content, running the
client and server, checks). Contributors and agents: [CLAUDE.md](CLAUDE.md)
and the Definition of Done in [docs/design/quality.md](docs/design/quality.md).

```bash
python3 tools/fetch_tools.py    # vcpkg (third-party libraries), sokol-shdc, ericw-tools
cmake --preset linux-gcc && cmake --build --preset linux-gcc -j 4 && ctest --preset linux-gcc
python3 tools/build_content.py --bin build/linux-gcc/bin --out build/linux-gcc/base
build/linux-gcc/bin/spellstrike -basedir build/linux-gcc/base +map ashford_gb
```
