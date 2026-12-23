# Wizard-Tactical-FPS

**SPELLSTRIKE** (working title): a 5v5, round-based, medieval-fantasy tactical FPS in the vein of Counter-Strike, Valorant and Call of Duty's Search and Destroy, where the guns are spells. Wizards, warlocks, mages and necromancers fight with fireballs, lightning, frost and summoned minions, with knights' blades and archers' bows as auxiliary weapons.

- **Look:** rendering inspired by Counter-Strike 1.6, Half-Life, Quake II and Halo: Combat Evolved (BSP worlds, radiosity lightmaps, light styles, colored dynamic lights, sprite effects).
- **Movement:** GoldSrc and Quake heritage (air strafing, strafe-jumping, crouch-jumping), tempered by tactical accuracy rules.
- **Engine:** custom C++20 engine ("Grimoire"), targeting 60 FPS on 2 GB RAM machines with integrated graphics. Grimoire is growing into a general-purpose engine with SPELLSTRIKE as its first consumer ([ADR-0016](docs/adr/ADR-0016-general-purpose-engine.md), [roadmap](docs/design/engine-generalization.md)); [`examples/sandbox`](examples/sandbox/README.md) is a second, engine-only game.

📄 **Read the full project plan: [docs/PROJECT_PLAN.md](docs/PROJECT_PLAN.md)**

🎯 **The offline 5v5 MVP against bots, with a downloadable playtest build: [docs/MVP_PLAN.md](docs/MVP_PLAN.md)**

🧙 **Current work, the pre-alpha "Spellcraft" (spells with their own mechanics, five maps, ten remodelled characters, measured on 2 GB): [docs/PREALPHA_PLAN.md](docs/PREALPHA_PLAN.md)**

## Status

Phase 0 ("Spikes") engineering and Phase 1 ("First Light") are implemented:
the Grimoire engine core, renderer, audio, collision, movement, netcode, the
dedicated server and a playable sandbox client (`apps/spellstrike`: listen
server with prediction, HUD, Fireball and Stormcaller, bots, demos and
`timedemo`). Gate measurements on the hardware lab are still to come. The
newest report is in [docs/status/](docs/status/).

On top of that the game exists: the offline MVP (Sunder 5v5 against bots:
plant and Seal, economy and buy menu, archetypes, menus) and private online
play. The pre-alpha ([PREALPHA_PLAN.md](docs/PREALPHA_PLAN.md),
[ADR-0022](docs/adr/ADR-0022-prealpha-spellcraft.md)) replaces the MVP's
arsenal with spells that have their own mechanics (a held flame stream and
lightning arc, chains, ricocheting bolts, ball lightning, ice and stone
walls, a wind leap, healing and slowing ground, a snare glyph) while keeping
the MVP's stop-to-cast aiming; adds five maps that are checked by rule
(Ashford Keep, Mirewood Abbey, the Spire of Vel'Thar, Emberforge, Frostmere
Harbor); and gives the ten characters new models, a 30-clip animation set,
held foci, placeholder voices with captions and two team schemes, light
Wardens and dark Covenant. A memory check measures every shipped map
against the 640 MB ceiling of the 2 GB target.

From here the roadmap builds the game on the engine: engine and tool work is
added only when a game feature of the current phase needs it, in a form any
game could use ([PROJECT_PLAN §19](docs/PROJECT_PLAN.md#19-production-roadmap),
[ADR-0018](docs/adr/ADR-0018-roadmap-scope.md)).

## New to the code?

1. Build and run it: [BUILDING.md](BUILDING.md).
2. Read sections 1 to 3 of the [coding guide](docs/design/coding-guide.md):
   what matters most, how to find your way, and how code is kept simple here.
3. Skim [architecture.md](docs/design/architecture.md) §1 and §2 for the
   layout and which module may use which.
4. Look up words you do not know in the [glossary](docs/glossary.md).

A first change usually goes like this: find the module in the table of
[CLAUDE.md](CLAUDE.md#where-things-are), read the comment at the top of its
header and its design document, find its tests in `tests/unit/<module>/`,
write a failing test, make it pass, then run `python3 tools/dev.py test` and
`python3 tools/dev.py lint`. The full list of what "finished" means is the
Definition of Done in [quality.md](docs/design/quality.md).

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
