# Design documents

This folder holds the working designs that refine
[PROJECT_PLAN.md](../PROJECT_PLAN.md): engine contracts that code is written
against, and the Phase 0 paper designs (rules, economy, archetypes, modes,
movement, arsenal, look, lab). Architecture decisions with lasting consequences
are recorded separately as ADRs in [docs/adr/](../adr/README.md).

## Index

### Engine and technology

| Document | What it is | Owners | Used by |
|---|---|---|---|
| [architecture.md](architecture.md) | Module contract for Phases 0–1: repository layout, dependency rules, build and code conventions, coordinates and units, content flow, the map bridge, main loops, cvars, testing | Technical director | Every engineer |
| [core.md](core.md) | API guide to `engine/core`: errors and logging, tagged memory and budgets, containers, math, cvars and commands, console, GDF, bitstreams, RNG, time, jobs | Technical director | Every engineer |
| [formats.md](formats.md) | Every content format: `.gbsp`, `.gpk`, `.gtex`, `.gmdl`, the map bridge (`.map`, WAD2, ericw-tools), GDF files (`.gqc`, sprites, materials, sounds); open points in the contracts | Technical director, tools engineer | Tool writers, loader writers |
| [quality.md](quality.md) | Definition of Done, the standard task sequence, quality gates and tools (`tools/dev.py`): what runs where, test kinds, static analysis policy, the render test contract | QA lead, technical director | Every engineer, reviewers, CI |
| [fs.md](fs.md) | `engine/fs`: virtual paths, search path, reading, writing to the user directory, `.gpk` packs, `exec` through the VFS, hot reload, `pakc` | Technical director | Every loader, tools |
| [collision.md](collision.md) | `engine/collision`: swept-box and ray traces (trace semantics, bevels), point/box contents, movers, hitbox rays, validation of untrusted data, determinism, `CollisionBuilder` | Technical director | pmove, spells, game server, render |
| [grimc.md](grimc.md) | The Phase 1 map pipeline: `grimc bridge` (ericw-tools), BSP2 → `.gbsp` conversion (faces, lightmaps, PVS, collision brushes, light grid), `engine/bsp` runtime (`BspMap`, `EntityList`, `GbspWriter`), `grimc validate` | Tools engineer, rendering engineer | Map pipeline, level designers, loader writers |
| [content-tools.md](content-tools.md) | `texc` (textures, cube maps, `.gtex`), `modelc` (glTF → `.gmdl`, `.gqc`) and the runtime model side `engine/anim` | Tools engineer | Content pipeline, artists, renderer |
| [render.md](render.md) | `engine/platform` and the `engine/render` core: frame and stages, pipelines and shaders, views, textures, buffers, 2D and fonts, console overlay, screenshots, `r_fixed_time`, `r_speeds`, backends (GL 4.1, D3D11) | Rendering engineer | Renderer modules, game client |
| [render-world.md](render-world.md) | World renderer v1: BSP world stages, materials, lightmaps and light styles, PVS visibility and batching, sky, fog, brush entities, presets, `world_stats` | Rendering engineer | Game client, render tests |
| [render-models-fx.md](render-models-fx.md) | Model and effects renderer: scene binding, skinned models, sprites, glows, particles, beams, trails, decals, shadows, the viewmodel, `fx.gdf`, `modelview` | Rendering engineer | Game client, VFX |
| [audio.md](audio.md) | `engine/audio` v1: miniaudio device, our mixer, 3D spatialisation, occlusion, voice stealing, music/ambience streams, budgets | Technical director | Game client, sound designer |
| [net.md](net.md) | `engine/net`: transport contract (loopback, ENet, fake lag/loss), `NetConnection` (sequences, acks, reliable channel), `ClockSync`, robustness, threading | Network and server engineer | Game netcode |
| [netcode.md](netcode.md) | Game netcode: netfields and delta codec, messages, `NetServer` (playout, relevancy, rate), `NetClient` (prediction, reconciliation, interpolation), net_graph, client cvars | Network and server engineer | Game server and client, bots, `spike_netsim` |
| [pmove.md](pmove.md) | pmove v1: the deterministic player movement tick (duck, ladders, jump, friction, step-slide, air, water), `MoveVars`, events, golden tests | Gameplay engineers | Game server, predicting client, `movelab` |
| [game.md](game.md) | Server-side game world (Phase 1 sandbox): entities, replicated state, config strings, the tick, events, damage, players and items, extension points, GDEM demos, bots and routes, the dedicated server | Gameplay engineers | Server, netcode, client |
| [spells.md](spells.md) | Spell system: `items.gdf` cast blocks, the shared cast step, effect primitives (hitscan, cone, melee, projectiles, knockback, status), hit boxes and lag compensation | Gameplay engineers | Game server, predicting client, designers |
| [client.md](client.md) | The game client (`apps/spellstrike`, `game/client`): process and main loop, listen server and connections, input, presentation, HUD v0, demos, free camera and the render test contract | Gameplay engineers | Client work, render and smoke tests |
| [rendering-look.md](rendering-look.md) | The visual reference board in words: 14 traits, do and don't, and the canonical screenshot checklist (S01–S16) for every milestone | Rendering engineer, art lead | Renderer, artists, milestone reviews |
| [hardware-lab.md](hardware-lab.md) | Reference rigs, procurement, OS and driver setup, memory truncation, measurement protocol, gate criteria and result templates | QA lead | Performance gates (Spike A onward) |

### Spikes (Phase 0 measurements)

Each spike note records how to reproduce a Phase 0 gate measurement
(PROJECT_PLAN §19.1), the results and the open items; the design and API
live in the engine document it links.

| Document | Spike and gate | Status | Design |
|---|---|---|---|
| [spike-a.md](spike-a.md) | Spike A: map viewer and world benchmark; ≥ 200 FPS on the HD 520 rig with < 250 MB RAM | Done on the dev VM (llvmpipe); hardware lab runs pending | [render-world.md](render-world.md) |
| [spike-b.md](spike-b.md) | Spike B: pmove in the movement lab (`movelab`) against the movement-metrics targets; feel panel approval | pmove v1 measured; feel panel pending | [pmove.md](pmove.md) |
| [spike-c.md](spike-c.md) | Spike C: 10 headless clients with prediction, stable at 100 ms RTT / 2 % loss (`spike_netsim`) | Gate passed | [netcode.md](netcode.md), [net.md](net.md) |
| [spike-d.md](spike-d.md) | Spike D: data-driven spells, Fireball and Stormcaller from GDF definitions in the gray-box map | Acceptance run recorded; open items listed | [spells.md](spells.md) |

### Game design (Phase 0 paper designs)

| Document | What it is | Generated parts | Implemented in |
|---|---|---|---|
| [sunder-rules.md](sunder-rules.md) | The flagship mode's complete rules: state machine, timers in ticks, the Rift Seed's life cycle, the tick-by-tick end-of-round order, edge cases, halftime and overtime, disconnects | — | Phase 3 rules module |
| [economy.md](economy.md) | Income, loss-bonus ladder, buy archetypes, price and power, a 24-round worked example, a Monte-Carlo anti-snowball study | 4 blocks from `econ_sim.py` | Phase 3 |
| [archetypes.md](archetypes.md) | Eight archetypes (passive and signature spell each), the Classic rule set, balance rules | — | Phases 3–4 |
| [modes.md](modes.md) | Every mode as a rules module plus a cvar bundle: Sunder, Skirmish, Arena, Retakes, Practice, Spellbook; config bundles | — | Phases 2–5 |
| [movement-metrics.md](movement-metrics.md) | Jump heights, speeds, counter-strafe timings, air strafing, bunny-hop limits, falls, slopes, gaps, map timings; findings that need a decision | Section 5 from `movement_calc.py` | pmove v0, golden tests, gray-box maps |
| [spell-list-v1.md](spell-list-v1.md) | Every v1 item and attack: numbers, role, counterplay, readability, primitive mapping; gaps in the primitive set | Section 10 from `check_arsenal.py` | Phases 2–4 |
| [ttk-tables.md](ttk-tables.md) | Shots and time to kill for every attack against every ward state, range falloff, balance checks | Whole file from `ttk_calc.py` | Balance reviews |
| [open-decisions.md](open-decisions.md) | Every open design or business decision with owner, deadline and evidence; decided records (D-2 archetypes, D-9 engine, D-23 GL floor) | — | Producer, gate reviews |

### Suggested reading order

1. New engineers: [architecture.md](architecture.md) →
   [quality.md](quality.md) (how a change is finished and checked) →
   [core.md](core.md) → [formats.md](formats.md) → the ADRs → the module
   document of the area you work in. For the game as a whole:
   [client.md](client.md) → [game.md](game.md) → [netcode.md](netcode.md) →
   [pmove.md](pmove.md) / [spells.md](spells.md).
2. New designers: [sunder-rules.md](sunder-rules.md) →
   [economy.md](economy.md) → [spell-list-v1.md](spell-list-v1.md) →
   [archetypes.md](archetypes.md) → [movement-metrics.md](movement-metrics.md).
3. Gate reviewers: [open-decisions.md](open-decisions.md) →
   [quality.md](quality.md) → [hardware-lab.md](hardware-lab.md) →
   the spike notes → [rendering-look.md](rendering-look.md).

## Conventions

* **Header table.** Each design document starts with a table giving its status
  (with version and date), owners by role, its inputs in the plan and related
  documents.
* **The plan wins, unless a document says otherwise.** Where a design document
  proposes a change to the plan, it says so explicitly, and the change is listed
  in [open-decisions.md](open-decisions.md) under "Plan text to update".
* **Units and conventions** follow [architecture.md §5](architecture.md#5-coordinate-system-and-units):
  1 unit = 1 inch, 64 Hz ticks, durations converted to ticks with
  `ceil(seconds × tick_rate)`.
* **Assumptions are labelled.** Any number not given by the plan is marked as an
  assumption where it is used and listed in one place
  ([ttk-tables.md §11](ttk-tables.md#11-assumptions-values-not-given-in-the-plan)
  for combat numbers).
* **No third-party trademarks in game content** (item, archetype, mode and map
  names, assets, in-game text). Design and engineering text may name other
  games or engines only to describe genre conventions or technical lineage.

## Generated content

Numbers that are computed are never typed by hand. The tools in
[`tools/design/`](../../tools/design/README.md) use only the Python 3 standard
library and are deterministic (same output on every run and platform).

* `docs/design/ttk-tables.md` is written whole by `ttk_calc.py`.
* Other documents contain blocks delimited by
  `<!-- BEGIN GENERATED: python3 tools/design/<tool>.py [args] -->` and
  `<!-- END GENERATED -->`; the command in the marker produces the block.

```sh
python3 tools/design/update_docs.py           # regenerate every generated part
python3 tools/design/update_docs.py --check   # exit 1 if any document is stale (CI)
python3 tools/design/check_arsenal.py         # exit 1 if arsenal.csv and items.gdf disagree (CI)
```

Change the inputs (`tools/design/arsenal.csv`, the constants at the top of a
script), never the generated text, then rerun `update_docs.py` and commit the
inputs and the documents together.
