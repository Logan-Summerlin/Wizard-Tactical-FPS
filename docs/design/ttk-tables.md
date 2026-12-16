# Time-to-kill tables

> **Generated file.** Produced by `python3 tools/design/ttk_calc.py --out docs/design/ttk-tables.md` from `tools/design/arsenal.csv`, a transcription of [PROJECT_PLAN §9.8](../PROJECT_PLAN.md#98-the-arsenal). Do not edit by hand: change the CSV or the script and regenerate. All numbers are initial tuning targets (PROJECT_PLAN header note).

## 1. Model

* **Damage model:** the [§9.6](../PROJECT_PLAN.md#96-health-wards-and-damage-model) `ApplyDamage` code, transcribed exactly and evaluated in IEEE single precision (the engine uses `float`). Health 100, ward 100. A target dies at health ≤ 0.
* **`ward_pen`** is the fraction of damage that passes through the ward. While the ward holds, health loses `raw × ward_pen` and the ward loses `raw × (1 − ward_pen) × 0.5` (it drains at half rate). If the ward cost exceeds the remaining ward, the ward breaks mid-hit and absorbs only `ward / 0.5`.
* **Coverage:** *Ward* covers chest, arms, stomach and legs; *Ward + Hood* also covers the head. Damage without a hit group (area damage, melee, Fireball) is treated as body damage and is covered by either.
* **Hit groups:** head ×(per item), chest and arms ×1.0, stomach ×1.25, legs ×0.75. Rows marked † have no hit groups.
* **Time to kill (TTK)** = time from the first hit to the killing hit with perfect accuracy, every hit in the same group, no travel time, no recharge and no damage-over-time. Bursts use the dart spacing in the CSV; cones assume every pellet hits (the pellets needed are shown for one-blast kills); beams tick every 0.05 s.
* **Range falloff** is `damage × base^(distance / range)`, from the Stormcaller's `falloff 0.98 per 500` in the [§10.2](../PROJECT_PLAN.md#102-definition-format-gdf) GDF example; other items' falloffs are assumptions shared with `content/defs/items.gdf`. Every table except section 6 is at distance 0.

## 2. Per-hit damage

| Item | Damage | Head | Ward pen | Head raw | Chest raw | Chest to health (warded) | Ward drain per hit | Interval |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Dagger (slash) † | 12.5 | — | 85% | 12.5 | 12.5 | 10.62 | 0.94 | 0.4 s |
| Dagger (stab) † | 32.5 | — | 85% | 32.5 | 32.5 | 27.62 | 2.44 | 1 s |
| Arming Sword (slash) † | 20 | — | 85% | 20 | 20 | 17 | 1.5 | 0.55 s |
| Arming Sword (overhead) † | 50 | — | 85% | 50 | 50 | 42.5 | 3.75 | 1.1 s |
| Hex Wand | 14 | ×4 | 47% | 56 | 14 | 6.58 | 3.71 | 0.15 s |
| Warden Wand | 17.5 | ×4 | 50% | 70 | 17.5 | 8.75 | 4.38 | 0.17 s |
| Arcane Darts | 10 × 3 | ×3 | 60% | 30 | 10 | 6 | 2 | 0.5 s |
| Hand Crossbow | 35 | ×3 | 75% | 105 | 35 | 26.25 | 4.38 | 1.6 s |
| Thunder Rod | 31.5 | ×4 | 93% | 126 | 31.5 | 29.3 | 1.1 | 0.25 s |
| Frostshard Staff | 13 | ×3 | 60% | 39 | 13 | 7.8 | 2.6 | 0.075 s |
| Hellfire Censer | 7 × 8 | ×1.5 | 50% | 10.5 | 7 | 3.5 | 1.75 | 0.85 s |
| Gale Staff | 6.5 × 9 | ×1.5 | 50% | 9.75 | 6.5 | 3.25 | 1.62 | 0.9 s |
| Hunter's Longbow | 88 | ×4 | 85% | 352 | 88 | 74.8 | 6.6 | 1.15 s |
| Fireball Staff (direct) † | 60 | — | 70% | 60 | 60 | 42 | 9 | 1 s |
| Stormcaller Staff | 18 | ×4 | 77.5% | 72 | 18 | 13.95 | 2.03 | 0.1 s |
| Arcane Lancet | 16.5 | ×4 | 70% | 66 | 16.5 | 11.55 | 2.47 | 0.09 s |
| Chain Lightning Tome | 4.5 | ×1.5 | 80% | 6.75 | 4.5 | 3.6 | 0.45 | 0.05 s |
| Void Lance | 115 | ×4 | 97.5% | 460 | 115 | 112.12 | 1.44 | 1.5 s |
| Shield Bash (Bulwark) † | 20 | — | 85% | 20 | 20 | 17 | 1.5 | 0.8 s |

## 3. Shots to kill and TTK: No ward

Cell format: hits to kill (TTK). `1` means a one-hit kill.

| Item | Head | Chest / arms | Stomach | Legs |
| --- | ---: | ---: | ---: | ---: |
| Dagger (slash) † | 8 (2.800 s) | 8 (2.800 s) | 8 (2.800 s) | 8 (2.800 s) |
| Dagger (stab) † | 4 (3.000 s) | 4 (3.000 s) | 4 (3.000 s) | 4 (3.000 s) |
| Arming Sword (slash) † | 5 (2.200 s) | 5 (2.200 s) | 5 (2.200 s) | 5 (2.200 s) |
| Arming Sword (overhead) † | 2 (1.100 s) | 2 (1.100 s) | 2 (1.100 s) | 2 (1.100 s) |
| Hex Wand | 2 (0.150 s) | 8 (1.050 s) | 6 (0.750 s) | 10 (1.350 s) |
| Warden Wand | 2 (0.170 s) | 6 (0.850 s) | 5 (0.680 s) | 8 (1.190 s) |
| Arcane Darts | 4 darts / 2 bursts (0.50 s) | 10 darts / 4 bursts (1.50 s) | 8 darts / 3 bursts (1.05 s) | 14 darts / 5 bursts (2.05 s) |
| Hand Crossbow | 1 | 3 (3.200 s) | 3 (3.200 s) | 4 (4.800 s) |
| Thunder Rod | 1 | 4 (0.750 s) | 3 (0.500 s) | 5 (1.000 s) |
| Frostshard Staff | 3 (0.150 s) | 8 (0.525 s) | 7 (0.450 s) | 11 (0.750 s) |
| Hellfire Censer | 2 blasts (0.85 s) | 2 blasts (0.85 s) | 2 blasts (0.85 s) | 3 blasts (1.70 s) |
| Gale Staff | 2 blasts (0.90 s) | 2 blasts (0.90 s) | 2 blasts (0.90 s) | 3 blasts (1.80 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) | 1 | 2 (1.150 s) |
| Fireball Staff (direct) † | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) |
| Stormcaller Staff | 2 (0.100 s) | 6 (0.500 s) | 5 (0.400 s) | 8 (0.700 s) |
| Arcane Lancet | 2 (0.090 s) | 7 (0.540 s) | 5 (0.360 s) | 9 (0.720 s) |
| Chain Lightning Tome | 15 ticks (0.70 s) | 23 ticks (1.10 s) | 18 ticks (0.85 s) | 30 ticks (1.45 s) |
| Void Lance | 1 | 1 | 1 | 2 (1.500 s) |
| Shield Bash (Bulwark) † | 5 (3.200 s) | 5 (3.200 s) | 5 (3.200 s) | 5 (3.200 s) |

## 4. Shots to kill and TTK: Ward (body only)

Cell format: hits to kill (TTK). `1` means a one-hit kill.

| Item | Head | Chest / arms | Stomach | Legs |
| --- | ---: | ---: | ---: | ---: |
| Dagger (slash) † | 10 (3.600 s) | 10 (3.600 s) | 10 (3.600 s) | 10 (3.600 s) |
| Dagger (stab) † | 4 (3.000 s) | 4 (3.000 s) | 4 (3.000 s) | 4 (3.000 s) |
| Arming Sword (slash) † | 6 (2.750 s) | 6 (2.750 s) | 6 (2.750 s) | 6 (2.750 s) |
| Arming Sword (overhead) † | 3 (2.200 s) | 3 (2.200 s) | 3 (2.200 s) | 3 (2.200 s) |
| Hex Wand | 2 (0.150 s) | 16 (2.250 s) | 13 (1.800 s) | 21 (3.000 s) |
| Warden Wand | 2 (0.170 s) | 12 (1.870 s) | 10 (1.530 s) | 16 (2.550 s) |
| Arcane Darts | 4 darts / 2 bursts (0.50 s) | 17 darts / 6 bursts (2.55 s) | 14 darts / 5 bursts (2.05 s) | 23 darts / 8 bursts (3.55 s) |
| Hand Crossbow | 1 | 4 (4.800 s) | 4 (4.800 s) | 6 (8.000 s) |
| Thunder Rod | 1 | 4 (0.750 s) | 3 (0.500 s) | 5 (1.000 s) |
| Frostshard Staff | 3 (0.150 s) | 13 (0.900 s) | 11 (0.750 s) | 18 (1.275 s) |
| Hellfire Censer | 2 blasts (0.85 s) | 4 blasts (2.55 s) | 3 blasts (1.70 s) | 5 blasts (3.40 s) |
| Gale Staff | 2 blasts (0.90 s) | 4 blasts (2.70 s) | 3 blasts (1.80 s) | 5 blasts (3.60 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) |
| Fireball Staff (direct) † | 3 (2.000 s) | 3 (2.000 s) | 3 (2.000 s) | 3 (2.000 s) |
| Stormcaller Staff | 2 (0.100 s) | 8 (0.700 s) | 6 (0.500 s) | 10 (0.900 s) |
| Arcane Lancet | 2 (0.090 s) | 9 (0.720 s) | 7 (0.540 s) | 12 (0.990 s) |
| Chain Lightning Tome | 15 ticks (0.70 s) | 28 ticks (1.35 s) | 23 ticks (1.10 s) | 38 ticks (1.85 s) |
| Void Lance | 1 | 1 | 1 | 2 (1.500 s) |
| Shield Bash (Bulwark) † | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) |

## 5. Shots to kill and TTK: Ward + Hood

Cell format: hits to kill (TTK). `1` means a one-hit kill.

| Item | Head | Chest / arms | Stomach | Legs |
| --- | ---: | ---: | ---: | ---: |
| Dagger (slash) † | 10 (3.600 s) | 10 (3.600 s) | 10 (3.600 s) | 10 (3.600 s) |
| Dagger (stab) † | 4 (3.000 s) | 4 (3.000 s) | 4 (3.000 s) | 4 (3.000 s) |
| Arming Sword (slash) † | 6 (2.750 s) | 6 (2.750 s) | 6 (2.750 s) | 6 (2.750 s) |
| Arming Sword (overhead) † | 3 (2.200 s) | 3 (2.200 s) | 3 (2.200 s) | 3 (2.200 s) |
| Hex Wand | 4 (0.450 s) | 16 (2.250 s) | 13 (1.800 s) | 21 (3.000 s) |
| Warden Wand | 3 (0.340 s) | 12 (1.870 s) | 10 (1.530 s) | 16 (2.550 s) |
| Arcane Darts | 6 darts / 2 bursts (0.60 s) | 17 darts / 6 bursts (2.55 s) | 14 darts / 5 bursts (2.05 s) | 23 darts / 8 bursts (3.55 s) |
| Hand Crossbow | 2 (1.600 s) | 4 (4.800 s) | 4 (4.800 s) | 6 (8.000 s) |
| Thunder Rod | 1 | 4 (0.750 s) | 3 (0.500 s) | 5 (1.000 s) |
| Frostshard Staff | 5 (0.300 s) | 13 (0.900 s) | 11 (0.750 s) | 18 (1.275 s) |
| Hellfire Censer | 3 blasts (1.70 s) | 4 blasts (2.55 s) | 3 blasts (1.70 s) | 5 blasts (3.40 s) |
| Gale Staff | 3 blasts (1.80 s) | 4 blasts (2.70 s) | 3 blasts (1.80 s) | 5 blasts (3.60 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) |
| Fireball Staff (direct) † | 3 (2.000 s) | 3 (2.000 s) | 3 (2.000 s) | 3 (2.000 s) |
| Stormcaller Staff | 2 (0.100 s) | 8 (0.700 s) | 6 (0.500 s) | 10 (0.900 s) |
| Arcane Lancet | 3 (0.180 s) | 9 (0.720 s) | 7 (0.540 s) | 12 (0.990 s) |
| Chain Lightning Tome | 19 ticks (0.90 s) | 28 ticks (1.35 s) | 23 ticks (1.10 s) | 38 ticks (1.85 s) |
| Void Lance | 1 | 1 | 1 | 2 (1.500 s) |
| Shield Bash (Bulwark) † | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) |

## 6. Range falloff

### 6.1 Stormcaller (the plan's example)

| Distance (u) | Chest raw | Chest, no ward | Chest, ward | Stomach, ward | 1 head, no hood | 1 head, hood |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 18 | 6 (0.500 s) | 8 (0.700 s) | 6 (0.500 s) | no | no |
| 250 | 17.82 | 6 (0.500 s) | 8 (0.700 s) | 6 (0.500 s) | no | no |
| 500 | 17.64 | 6 (0.500 s) | 8 (0.700 s) | 6 (0.500 s) | no | no |
| 1000 | 17.29 | 6 (0.500 s) | 8 (0.700 s) | 6 (0.500 s) | no | no |
| 1500 | 16.94 | 6 (0.500 s) | 8 (0.700 s) | 7 (0.600 s) | no | no |
| 2000 | 16.6 | 7 (0.600 s) | 8 (0.700 s) | 7 (0.600 s) | no | no |
| 2500 | 16.27 | 7 (0.600 s) | 8 (0.700 s) | 7 (0.600 s) | no | no |
| 3000 | 15.95 | 7 (0.600 s) | 9 (0.800 s) | 7 (0.600 s) | no | no |
| 3500 | 15.63 | 7 (0.600 s) | 9 (0.800 s) | 7 (0.600 s) | no | no |
| 4000 | 15.31 | 7 (0.600 s) | 9 (0.800 s) | 7 (0.600 s) | no | no |

Breakpoints (distance at which one more bolt is needed), found by bisection on the same float model:

| Breakpoint | Falloff 0.98 / 500 (plan) | What-if: 0.99 / 500 |
| --- | ---: | ---: |
| Chest, no ward: 6 → 7 bolts | 1905 u | 3829 u |
| Chest, ward: 8 → 9 bolts | 2716 u | 5460 u |
| Head through a Hood: 2 → 3 bolts | 2716 u | 5460 u |
| Head, no hood: 2 → 3 bolts | 9025 u | 18141 u |

Map metrics for context ([§14.1](../PROJECT_PLAN.md#141-scale-and-metrics)): typical sightline ≤ 3,000 u, maximum 4,000 u.

### 6.2 Every item with a falloff

The plan gives a falloff only for the Stormcaller. `content/defs/items.gdf` also gives the wands, the Thunder Rod, the Arcane Lancet and the cones one; the CSV carries the same values, flagged as assumptions. Breakpoints up to the maximum sightline (4,000 u) or the item's range:

| Item | Falloff | Checked to | Chest, no ward | Chest, ward | Head, no hood | Head, hood |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Hex Wand | 0.85 per 500 u | 4,000 u | 8 → 9 bolts at 349 u | 16 → 17 bolts at 158 u | 2 bolts at 0 u, 3 from 349 u | 4 bolts at 0 u, 5 from 158 u |
| Warden Wand | 0.88 per 500 u | 4,000 u | 6 → 7 bolts at 191 u | 12 → 13 bolts at 191 u | 2 bolts at 0 u, 3 from 1,316 u | 3 bolts at 0 u, 4 from 191 u |
| Thunder Rod | 0.8 per 500 u | 4,000 u | 4 → 5 bolts at 518 u | 4 → 5 bolts at 355 u | one-shots up to 518 u | one-shots up to 355 u |
| Hellfire Censer | 0.5 per 500 u | 500 u | 2 → 3 blasts at 82 u | 4 → 5 blasts at 82 u | 2 blasts at 0 u, 3 from 374 u | 3 blasts at 0 u, 4 from 167 u |
| Gale Staff | 0.5 per 450 u | 450 u | 2 → 3 blasts at 102 u | 4 → 5 blasts at 102 u | 2 blasts at 0 u, 3 from 365 u | 3 blasts at 0 u, 4 from 178 u |
| Stormcaller Staff | 0.98 per 500 u | 4,000 u | 6 → 7 bolts at 1,905 u | 8 → 9 bolts at 2,716 u | 2 bolts at 0 u | 2 bolts at 0 u, 3 from 2,716 u |
| Arcane Lancet | 0.98 per 500 u | 4,000 u | 7 → 8 bolts at 3,566 u | 9 → 10 bolts at 959 u | 2 bolts at 0 u | 3 bolts at 0 u |

**Check the content assumptions:** these short-range breakpoints come from falloffs the plan does not specify. They are strong design statements (pistols and cones lose their kill thresholds quickly) and need a design sign-off ([open-decisions.md](open-decisions.md) D-19):

* Hex Wand: the 8-bolt unwarded body kill holds only within 349 u.
* Warden Wand: the 6-bolt unwarded body kill holds only within 191 u.
* Thunder Rod: the 4-bolt unwarded body kill holds only within 518 u.
* Thunder Rod: the unhooded one-shot headshot holds only within 518 u.
* Hellfire Censer: the 2-blast unwarded body kill holds only within 82 u.
* Gale Staff: the 2-blast unwarded body kill holds only within 102 u.

## 7. Marked targets (+10% damage taken)

Hex Mark ([§9.5](../PROJECT_PLAN.md#95-archetypes)) makes the target take +10% damage for 4 s. The multiplier is applied to the raw damage before the ward. Rows where a breakpoint moves are flagged.

| Item | Chest, no ward | Marked | Chest, ward | Marked | Marked 1 head vs hood | Breakpoint? |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Hex Wand | 8 (1.050 s) | 7 (0.900 s) | 16 (2.250 s) | 14 (1.950 s) | no | **yes** |
| Warden Wand | 6 (0.850 s) | 6 (0.850 s) | 12 (1.870 s) | 11 (1.700 s) | no | **yes** |
| Arcane Darts | 10 darts / 4 bursts (1.50 s) | 10 darts / 4 bursts (1.50 s) | 17 darts / 6 bursts (2.55 s) | 16 darts / 6 bursts (2.50 s) | no | **yes** |
| Hand Crossbow | 3 (3.200 s) | 3 (3.200 s) | 4 (4.800 s) | 4 (4.800 s) | no | no |
| Thunder Rod | 4 (0.750 s) | 3 (0.500 s) | 4 (0.750 s) | 4 (0.750 s) | kills | **yes** |
| Frostshard Staff | 8 (0.525 s) | 7 (0.450 s) | 13 (0.900 s) | 12 (0.825 s) | no | **yes** |
| Hellfire Censer | 2 blasts (0.85 s) | 2 blasts (0.85 s) | 4 blasts (2.55 s) | 4 blasts (2.55 s) | no | **yes** |
| Gale Staff | 2 blasts (0.90 s) | 2 blasts (0.90 s) | 4 blasts (2.70 s) | 4 blasts (2.70 s) | no | **yes** |
| Hunter's Longbow | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) | kills | no |
| Stormcaller Staff | 6 (0.500 s) | 6 (0.500 s) | 8 (0.700 s) | 7 (0.600 s) | no | **yes** |
| Arcane Lancet | 7 (0.540 s) | 6 (0.450 s) | 9 (0.720 s) | 8 (0.630 s) | no | **yes** |
| Chain Lightning Tome | 23 ticks (1.10 s) | 21 ticks (1.00 s) | 28 ticks (1.35 s) | 26 ticks (1.25 s) | no | **yes** |
| Void Lance | 1 | 1 | 1 | 1 | kills | no |

## 8. Minions

Minions ([§9.11](../PROJECT_PLAN.md#911-minions-and-necromancy)) have no ward and **die to any headshot**, so only body hits are listed.

| Item | Skeleton (60 HP), chest | Thrall (150 HP), chest |
| --- | ---: | ---: |
| Dagger (slash) | 5 (1.600 s) | 12 (4.400 s) |
| Dagger (stab) | 2 (1.000 s) | 5 (4.000 s) |
| Arming Sword (slash) | 3 (1.100 s) | 8 (3.850 s) |
| Arming Sword (overhead) | 2 (1.100 s) | 3 (2.200 s) |
| Hex Wand | 5 (0.600 s) | 11 (1.500 s) |
| Warden Wand | 4 (0.510 s) | 9 (1.360 s) |
| Arcane Darts | 6 darts / 2 bursts (0.60 s) | 15 darts / 5 bursts (2.10 s) |
| Hand Crossbow | 2 (1.600 s) | 5 (6.400 s) |
| Thunder Rod | 2 (0.250 s) | 5 (1.000 s) |
| Frostshard Staff | 5 (0.300 s) | 12 (0.825 s) |
| Hellfire Censer | 2 blasts (0.85 s) | 3 blasts (1.70 s) |
| Gale Staff | 2 blasts (0.90 s) | 3 blasts (1.80 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) |
| Fireball Staff (direct) | 1 | 3 (2.000 s) |
| Stormcaller Staff | 4 (0.300 s) | 9 (0.800 s) |
| Arcane Lancet | 4 (0.270 s) | 10 (0.810 s) |
| Chain Lightning Tome | 14 ticks (0.65 s) | 34 ticks (1.65 s) |
| Void Lance | 1 | 2 (1.500 s) |

Damage dealt *by* minions and Shield Bash to a player (100 HP):

| Attacker | Damage | Swing interval | Hits to kill, no ward | Hits to kill, ward |
| --- | ---: | ---: | ---: | ---: |
| Shield Bash (Bulwark) | 20 | 0.8 s | 5 (3.2 s) | 6 (4.0 s) |
| Skeleton | 20 | 1 s | 5 (4.0 s) | 6 (5.0 s) |
| Thrall | 35 | 1 s | 3 (2.0 s) | 4 (3.0 s) |

## 9. Area and utility damage

| Source (at the centre) | Damage | Ward pen | Unwarded target after | Warded target after |
| --- | ---: | ---: | ---: | ---: |
| Thunder Rune | 98 | 60% | 2 HP | 41.2 HP, 80.4 ward |
| Fireball Staff (splash only) | 27.5 | 70% | 72.5 HP | 80.75 HP, 95.88 ward |
| Fireball Staff (greater splash) | 35 | 70% | 65 HP | 75.5 HP, 94.75 ward |
| Fireball Staff (direct) | 60 | 70% | 40 HP | 58 HP, 91 ward |

| Field | Damage per second | Target | Time standing in the field to die |
| --- | ---: | ---: | ---: |
| Dragonfire only | 35 | No ward | 2.86 s |
| Dragonfire only | 35 | Ward | 5.72 s |
| Dragonfire + Burn | 39 | No ward | 2.58 s |
| Dragonfire + Burn | 39 | Ward | 5.14 s |

## 10. Balance targets check ([§9.15](../PROJECT_PLAN.md#915-balance-philosophy))

| # | Target | Computed | Verdict | Notes |
| --- | --- | --- | --- | --- |
| 1 | Stormcaller, unwarded body: 3 bolts, about 0.2 s | 6 bolts, 0.500 s at 0 u; 4 bolts beyond 1905 u | **MISMATCH** | Holds to 1905 u only: range falloff (0.98 per 500) makes it 4 bolts on long sightlines (typical max 3,000 u, §14.1). |
| 2 | Lancet, unwarded body: 4 bolts, about 0.27 s | 7 bolts, 0.540 s | **MISMATCH** |  |
| 3 | One headshot kills (rifles, unwarded or Ward without Hood) | Stormcaller: 72 dmg, Lancet: 66 dmg | **MISMATCH** |  |
| 4 | Stormcaller one-shots the head even through a Hood (Lancet does not) | Stormcaller 55.8 to health at 0 u, kills up to 2716 u; Lancet leaves 53.8 HP | **MISMATCH** | Holds to 2716 u only (falloff). With falloff 0.99 per 500 the hood one-shot holds to 5460 u. |
| 5 | Stormcaller, warded body: 4 bolts, about 0.3 s | 8 bolts, 0.700 s at 0 u; 5 bolts beyond 2716 u | **MISMATCH** | Holds to 2716 u only (falloff). |
| 6 | Lancet, warded body: 5 bolts, about 0.36 s | 9 bolts, 0.720 s | **MISMATCH** |  |
| 7 | Frostshard, unwarded body: 4 shards, about 0.23 s | 8 shards, 0.525 s | **MISMATCH** |  |
| 8 | Void Lance: one body shot kills unless hit in the legs | chest/arms/stomach kill in every ward state; legs deal 86.25 (no kill) | **PASS** |  |
| 9 | Longbow: headshot kills; two body shots | head kills in every ward state; chest needs 2 in every ward state; exceptions: stomach with no ward: 1 | **PARTIAL** | A stomach arrow deals 110 and one-shots unwarded targets. Accept (a reward for precise aim, like the Void Lance), or lower the Longbow to 79 damage (stomach 98.75) to make it strictly two body shots. |
| 10 | Fireball: direct hit plus splash kills unwarded; warded players need a follow-up | unwarded: 40 HP; warded: 58 HP left | **MISMATCH** |  |

**Summary:** 1 of 10 targets pass unconditionally. 3 hold only at close and medium range because of the Stormcaller's range falloff: its 6-bolt body kill ends at 1905 u and its hooded 2-bolt head kill at 2716 u, both inside the 3,000 u typical sightline. Either accept this as intended long-range softening (and say so in §9.15), or change the falloff to 0.99 per 500 (6-bolt kill to 3829 u, hooded head kill to 5460 u). Other partial or failed targets: #2, #3, #6, #7, #9, #10 (see notes). These decisions are tracked in [open-decisions.md](open-decisions.md).

## 11. Assumptions (values not given in the plan)

These cells in the CSV are assumptions made so the tables can be computed. Each needs a design sign-off before the damage model is implemented (Phase 2, [open-decisions.md](open-decisions.md)).

| Row | Assumed fields |
| --- | --- |
| Dagger (slash) | ward_pen, hit_groups |
| Dagger (stab) | ward_pen, hit_groups |
| Dagger (backstab slash) | ward_pen, hit_groups |
| Dagger (backstab stab) | ward_pen, hit_groups |
| Arming Sword (slash) | ward_pen, hit_groups |
| Arming Sword (overhead) | ward_pen, hit_groups |
| Arming Sword (backstab slash) | ward_pen, hit_groups |
| Hex Wand | falloff_base, falloff_dist |
| Warden Wand | falloff_base, falloff_dist |
| Arcane Darts | count_spacing_s |
| Hand Crossbow | recharge_s |
| Thunder Rod | falloff_base, falloff_dist |
| Frostshard Staff | recharge_s |
| Hellfire Censer | recharge_s, falloff_base, falloff_dist |
| Gale Staff | recharge_s, falloff_base, falloff_dist |
| Hunter's Longbow | recharge_s |
| Fireball Staff (direct) | recharge_s |
| Arcane Lancet | recharge_s, falloff_base, falloff_dist |
| Void Lance | recharge_s |
| Dragonfire Flask (field) | ward_pen |
| Thunder Rune | ward_pen |
| Shield Bash (Bulwark) | ward_pen, interval_s |
| Skeleton | ward_pen |
| Thrall | ward_pen, interval_s |

* Melee ward penetration is assumed at 85% and melee has no hit groups.
* Thunder Rune ward penetration is assumed at 60% and Dragonfire at 50% (the plan only says "ward reduces it").
* Falloffs other than the Stormcaller's, and recharge times the plan leaves open, follow `content/defs/items.gdf`. `python3 tools/design/check_arsenal.py` verifies that the CSV and the GDF agree.
* Arcane Darts spacing inside a burst is assumed at 0.05 s.
* Shield Bash and Thrall swing intervals are assumed (Shield Bash 0.8 s, Thrall 1.0 s like the Skeleton).
* Damage over time (Burn 4 dps for 3 s) is excluded from TTK except in the Dragonfire table.

