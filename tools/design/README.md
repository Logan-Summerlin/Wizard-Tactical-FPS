# tools/design

Calculators behind the Phase 0 design documents in
[docs/design/](../../docs/design/README.md). All scripts:

* run with plain `python3` (3.8 grammar or later; output verified identical
  on Python 3.11 and 3.13), standard library only;
* are deterministic: the same inputs give byte-identical output on every run
  and platform (fixed seeds, a SplitMix64 generator, IEEE single precision
  emulated with `struct` where the engine uses `float`);
* print Markdown, which `update_docs.py` splices into the documents.

| File | Purpose | Output |
|---|---|---|
| `arsenal.csv` | Machine-readable arsenal: one row per item attack, transcribed from PROJECT_PLAN §9.5, §9.8, §9.11–9.13. Values the plan leaves open are flagged in the `assumed` column and agree with `content/defs/items.gdf` | Input to the scripts below |
| `ttk_calc.py` | Shots and time to kill with the §9.6 damage model, range falloff, Marked, minions, area damage, balance checks | `docs/design/ttk-tables.md` (whole file) |
| `movement_calc.py` | Simulates pmove (§7.4–7.5) at 64 Hz: heights, speeds, timings, friction trap, air strafing, bunny hops, falls, slopes, gaps, map timings | `docs/design/movement-metrics.md` §5 |
| `econ_sim.py` | Sunder economy: loss-bonus ledger, price and power, a scripted 24-round worked example, Monte-Carlo comparison of rule variants (`--section`, `--matches`, `--seed`) | `docs/design/economy.md` generated blocks |
| `check_arsenal.py` | Compares `arsenal.csv` with `content/defs/items.gdf` (minimal GDF reader); exit 1 on a mismatch | `docs/design/spell-list-v1.md` §10 |
| `update_docs.py` | Regenerates every generated part of the design documents; `--check` exits 1 if any is stale | — |

## Usage

```sh
python3 tools/design/update_docs.py            # regenerate all generated parts
python3 tools/design/update_docs.py --check    # CI: fail if a document is stale
python3 tools/design/check_arsenal.py          # CI: fail if CSV and GDF disagree

python3 tools/design/ttk_calc.py --out docs/design/ttk-tables.md
python3 tools/design/movement_calc.py
python3 tools/design/econ_sim.py --section mc --matches 3000 --seed 20261214
```

The full Monte-Carlo study (`econ_sim.py`, 3,000 matches per variant, four
variants) takes about 15–20 s; everything else runs in under 2 s.

## Changing numbers

1. Edit the input: `arsenal.csv` for item numbers (keep `content/defs/items.gdf`
   in step; `check_arsenal.py` enforces it), or the named constants at the top
   of a script for movement and economy rules.
2. Run `python3 tools/design/update_docs.py`.
3. Read the diff of the generated tables, update any prose that quotes them, and
   commit inputs and documents together.
