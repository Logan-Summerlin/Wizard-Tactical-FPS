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
| [rendering-look.md](rendering-look.md) | The visual reference board in words: 14 traits, do and don't, and the canonical screenshot checklist (S01–S16) for every milestone | Rendering engineer, art lead | Renderer, artists, milestone reviews |
| [hardware-lab.md](hardware-lab.md) | Reference rigs, procurement, OS and driver setup, memory truncation, measurement protocol, gate criteria and result templates | QA lead | Performance gates (Spike A onward) |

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

1. New engineers: [architecture.md](architecture.md) → [core.md](core.md) →
   [formats.md](formats.md) → the ADRs.
2. New designers: [sunder-rules.md](sunder-rules.md) →
   [economy.md](economy.md) → [spell-list-v1.md](spell-list-v1.md) →
   [archetypes.md](archetypes.md) → [movement-metrics.md](movement-metrics.md).
3. Gate reviewers: [open-decisions.md](open-decisions.md) →
   [hardware-lab.md](hardware-lab.md) → [rendering-look.md](rendering-look.md).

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
