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
| Dagger (slash) † | 25 | — | 85% | 25 | 25 | 21.25 | 1.88 | 0.4 s |
| Dagger (stab) † | 65 | — | 85% | 65 | 65 | 55.25 | 4.88 | 1 s |
| Arming Sword (slash) † | 40 | — | 85% | 40 | 40 | 34 | 3 | 0.55 s |
| Arming Sword (overhead) † | 100 | — | 85% | 100 | 100 | 85 | 7.5 | 1.1 s |
| Hex Wand | 28 | ×4 | 47% | 112 | 28 | 13.16 | 7.42 | 0.15 s |
| Warden Wand | 35 | ×4 | 50% | 140 | 35 | 17.5 | 8.75 | 0.17 s |
| Arcane Darts | 20 × 3 | ×3 | 60% | 60 | 20 | 12 | 4 | 0.5 s |
| Hand Crossbow | 70 | ×3 | 75% | 210 | 70 | 52.5 | 8.75 | 1.6 s |
| Thunder Rod | 63 | ×4 | 93% | 252 | 63 | 58.59 | 2.21 | 0.25 s |
| Frostshard Staff | 26 | ×3 | 60% | 78 | 26 | 15.6 | 5.2 | 0.075 s |
| Hellfire Censer | 14 × 8 | ×1.5 | 50% | 21 | 14 | 7 | 3.5 | 0.85 s |
| Gale Staff | 13 × 9 | ×1.5 | 50% | 19.5 | 13 | 6.5 | 3.25 | 0.9 s |
| Hunter's Longbow | 88 | ×4 | 85% | 352 | 88 | 74.8 | 6.6 | 1.15 s |
| Fireball Staff (direct) † | 120 | — | 70% | 120 | 120 | 84 | 18 | 1 s |
| Stormcaller Staff | 36 | ×4 | 77.5% | 144 | 36 | 27.9 | 4.05 | 0.1 s |
| Arcane Lancet | 33 | ×4 | 70% | 132 | 33 | 23.1 | 4.95 | 0.09 s |
| Chain Lightning Tome | 9 | ×1.5 | 80% | 13.5 | 9 | 7.2 | 0.9 | 0.05 s |
| Void Lance | 115 | ×4 | 97.5% | 460 | 115 | 112.12 | 1.44 | 1.5 s |
| Shield Bash (Bulwark) † | 20 | — | 85% | 20 | 20 | 17 | 1.5 | 0.8 s |

## 3. Shots to kill and TTK: No ward

Cell format: hits to kill (TTK). `1` means a one-hit kill.

| Item | Head | Chest / arms | Stomach | Legs |
| --- | ---: | ---: | ---: | ---: |
| Dagger (slash) † | 4 (1.200 s) | 4 (1.200 s) | 4 (1.200 s) | 4 (1.200 s) |
| Dagger (stab) † | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) |
| Arming Sword (slash) † | 3 (1.100 s) | 3 (1.100 s) | 3 (1.100 s) | 3 (1.100 s) |
| Arming Sword (overhead) † | 1 | 1 | 1 | 1 |
| Hex Wand | 1 | 4 (0.450 s) | 3 (0.300 s) | 5 (0.600 s) |
| Warden Wand | 1 | 3 (0.340 s) | 3 (0.340 s) | 4 (0.510 s) |
| Arcane Darts | 2 darts / 1 burst (0.05 s) | 5 darts / 2 bursts (0.55 s) | 4 darts / 2 bursts (0.50 s) | 7 darts / 3 bursts (1.00 s) |
| Hand Crossbow | 1 | 2 (1.600 s) | 2 (1.600 s) | 2 (1.600 s) |
| Thunder Rod | 1 | 2 (0.250 s) | 2 (0.250 s) | 3 (0.500 s) |
| Frostshard Staff | 2 (0.075 s) | 4 (0.225 s) | 4 (0.225 s) | 6 (0.375 s) |
| Hellfire Censer | 1 blast (5/8 pellets) | 1 blast (8/8 pellets) | 1 blast (6/8 pellets) | 2 blasts (0.85 s) |
| Gale Staff | 1 blast (6/9 pellets) | 1 blast (8/9 pellets) | 1 blast (7/9 pellets) | 2 blasts (0.90 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) | 1 | 2 (1.150 s) |
| Fireball Staff (direct) † | 1 | 1 | 1 | 1 |
| Stormcaller Staff | 1 | 3 (0.200 s) | 3 (0.200 s) | 4 (0.300 s) |
| Arcane Lancet | 1 | 4 (0.270 s) | 3 (0.180 s) | 5 (0.360 s) |
| Chain Lightning Tome | 8 ticks (0.35 s) | 12 ticks (0.55 s) | 9 ticks (0.40 s) | 15 ticks (0.70 s) |
| Void Lance | 1 | 1 | 1 | 2 (1.500 s) |
| Shield Bash (Bulwark) † | 5 (3.200 s) | 5 (3.200 s) | 5 (3.200 s) | 5 (3.200 s) |

## 4. Shots to kill and TTK: Ward (body only)

Cell format: hits to kill (TTK). `1` means a one-hit kill.

| Item | Head | Chest / arms | Stomach | Legs |
| --- | ---: | ---: | ---: | ---: |
| Dagger (slash) † | 5 (1.600 s) | 5 (1.600 s) | 5 (1.600 s) | 5 (1.600 s) |
| Dagger (stab) † | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) |
| Arming Sword (slash) † | 3 (1.100 s) | 3 (1.100 s) | 3 (1.100 s) | 3 (1.100 s) |
| Arming Sword (overhead) † | 2 (1.100 s) | 2 (1.100 s) | 2 (1.100 s) | 2 (1.100 s) |
| Hex Wand | 1 | 8 (1.050 s) | 7 (0.900 s) | 11 (1.500 s) |
| Warden Wand | 1 | 6 (0.850 s) | 5 (0.680 s) | 8 (1.190 s) |
| Arcane Darts | 2 darts / 1 burst (0.05 s) | 9 darts / 3 bursts (1.10 s) | 7 darts / 3 bursts (1.00 s) | 12 darts / 4 bursts (1.60 s) |
| Hand Crossbow | 1 | 2 (1.600 s) | 2 (1.600 s) | 3 (3.200 s) |
| Thunder Rod | 1 | 2 (0.250 s) | 2 (0.250 s) | 3 (0.500 s) |
| Frostshard Staff | 2 (0.075 s) | 7 (0.450 s) | 6 (0.375 s) | 9 (0.600 s) |
| Hellfire Censer | 1 blast (5/8 pellets) | 2 blasts (0.85 s) | 2 blasts (0.85 s) | 3 blasts (1.70 s) |
| Gale Staff | 1 blast (6/9 pellets) | 2 blasts (0.90 s) | 2 blasts (0.90 s) | 3 blasts (1.80 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) |
| Fireball Staff (direct) † | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) |
| Stormcaller Staff | 1 | 4 (0.300 s) | 3 (0.200 s) | 5 (0.400 s) |
| Arcane Lancet | 1 | 5 (0.360 s) | 4 (0.270 s) | 6 (0.450 s) |
| Chain Lightning Tome | 8 ticks (0.35 s) | 14 ticks (0.65 s) | 12 ticks (0.55 s) | 19 ticks (0.90 s) |
| Void Lance | 1 | 1 | 1 | 2 (1.500 s) |
| Shield Bash (Bulwark) † | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) |

## 5. Shots to kill and TTK: Ward + Hood

Cell format: hits to kill (TTK). `1` means a one-hit kill.

| Item | Head | Chest / arms | Stomach | Legs |
| --- | ---: | ---: | ---: | ---: |
| Dagger (slash) † | 5 (1.600 s) | 5 (1.600 s) | 5 (1.600 s) | 5 (1.600 s) |
| Dagger (stab) † | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) |
| Arming Sword (slash) † | 3 (1.100 s) | 3 (1.100 s) | 3 (1.100 s) | 3 (1.100 s) |
| Arming Sword (overhead) † | 2 (1.100 s) | 2 (1.100 s) | 2 (1.100 s) | 2 (1.100 s) |
| Hex Wand | 2 (0.150 s) | 8 (1.050 s) | 7 (0.900 s) | 11 (1.500 s) |
| Warden Wand | 2 (0.170 s) | 6 (0.850 s) | 5 (0.680 s) | 8 (1.190 s) |
| Arcane Darts | 3 darts / 1 burst (0.10 s) | 9 darts / 3 bursts (1.10 s) | 7 darts / 3 bursts (1.00 s) | 12 darts / 4 bursts (1.60 s) |
| Hand Crossbow | 1 | 2 (1.600 s) | 2 (1.600 s) | 3 (3.200 s) |
| Thunder Rod | 1 | 2 (0.250 s) | 2 (0.250 s) | 3 (0.500 s) |
| Frostshard Staff | 3 (0.150 s) | 7 (0.450 s) | 6 (0.375 s) | 9 (0.600 s) |
| Hellfire Censer | 2 blasts (0.85 s) | 2 blasts (0.85 s) | 2 blasts (0.85 s) | 3 blasts (1.70 s) |
| Gale Staff | 2 blasts (0.90 s) | 2 blasts (0.90 s) | 2 blasts (0.90 s) | 3 blasts (1.80 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) |
| Fireball Staff (direct) † | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) | 2 (1.000 s) |
| Stormcaller Staff | 1 | 4 (0.300 s) | 3 (0.200 s) | 5 (0.400 s) |
| Arcane Lancet | 2 (0.090 s) | 5 (0.360 s) | 4 (0.270 s) | 6 (0.450 s) |
| Chain Lightning Tome | 10 ticks (0.45 s) | 14 ticks (0.65 s) | 12 ticks (0.55 s) | 19 ticks (0.90 s) |
| Void Lance | 1 | 1 | 1 | 2 (1.500 s) |
| Shield Bash (Bulwark) † | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) | 6 (4.000 s) |

## 6. Range falloff

### 6.1 Stormcaller (the plan's example)

| Distance (u) | Chest raw | Chest, no ward | Chest, ward | Stomach, ward | 1 head, no hood | 1 head, hood |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 36 | 3 (0.200 s) | 4 (0.300 s) | 3 (0.200 s) | kills | kills |
| 250 | 35.64 | 3 (0.200 s) | 4 (0.300 s) | 3 (0.200 s) | kills | kills |
| 500 | 35.28 | 3 (0.200 s) | 4 (0.300 s) | 3 (0.200 s) | kills | kills |
| 1000 | 34.57 | 3 (0.200 s) | 4 (0.300 s) | 3 (0.200 s) | kills | kills |
| 1500 | 33.88 | 3 (0.200 s) | 4 (0.300 s) | 4 (0.300 s) | kills | kills |
| 2000 | 33.21 | 4 (0.300 s) | 4 (0.300 s) | 4 (0.300 s) | kills | kills |
| 2500 | 32.54 | 4 (0.300 s) | 4 (0.300 s) | 4 (0.300 s) | kills | kills |
| 3000 | 31.89 | 4 (0.300 s) | 5 (0.400 s) | 4 (0.300 s) | kills | no |
| 3500 | 31.25 | 4 (0.300 s) | 5 (0.400 s) | 4 (0.300 s) | kills | no |
| 4000 | 30.63 | 4 (0.300 s) | 5 (0.400 s) | 4 (0.300 s) | kills | no |

Breakpoints (distance at which one more bolt is needed), found by bisection on the same float model:

| Breakpoint | Falloff 0.98 / 500 (plan) | What-if: 0.99 / 500 |
| --- | ---: | ---: |
| Chest, no ward: 3 → 4 bolts | 1905 u | 3829 u |
| Chest, ward: 4 → 5 bolts | 2716 u | 5460 u |
| Head through a Hood stops one-shotting | 2716 u | 5460 u |
| Head, no hood, stops one-shotting | 9025 u | 18141 u |

Map metrics for context ([§14.1](../PROJECT_PLAN.md#141-scale-and-metrics)): typical sightline ≤ 3,000 u, maximum 4,000 u.

### 6.2 Every item with a falloff

The plan gives a falloff only for the Stormcaller. `content/defs/items.gdf` also gives the wands, the Thunder Rod, the Arcane Lancet and the cones one; the CSV carries the same values, flagged as assumptions. Breakpoints up to the maximum sightline (4,000 u) or the item's range:

| Item | Falloff | Checked to | Chest, no ward | Chest, ward | Head, no hood | Head, hood |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Hex Wand | 0.85 per 500 u | 4,000 u | 4 → 5 bolts at 349 u | 8 → 9 bolts at 158 u | one-shots up to 349 u | 2 bolts at 0 u, 3 from 158 u |
| Warden Wand | 0.88 per 500 u | 4,000 u | 3 → 4 bolts at 191 u | 6 → 7 bolts at 191 u | one-shots up to 1,316 u | 2 bolts at 0 u, 3 from 1,316 u |
| Thunder Rod | 0.8 per 500 u | 4,000 u | 2 → 3 bolts at 518 u | 2 → 3 bolts at 355 u | one-shots up to 2,071 u | one-shots up to 1,908 u |
| Hellfire Censer | 0.5 per 500 u | 500 u | 1 → 2 blasts at 82 u | 2 → 3 blasts at 82 u | one-shots up to 374 u | 2 blasts at 0 u, 3 from 374 u |
| Gale Staff | 0.5 per 450 u | 450 u | 1 → 2 blasts at 102 u | 2 → 3 blasts at 102 u | one-shots up to 365 u | 2 blasts at 0 u, 3 from 365 u |
| Stormcaller Staff | 0.98 per 500 u | 4,000 u | 3 → 4 bolts at 1,905 u | 4 → 5 bolts at 2,716 u | kills at every range | one-shots up to 2,716 u |
| Arcane Lancet | 0.98 per 500 u | 4,000 u | 4 bolts at every range | 5 → 6 bolts at 3,566 u | kills at every range | 2 bolts at 0 u |

**Check the content assumptions:** these short-range breakpoints come from falloffs the plan does not specify. They are strong design statements (pistols and cones lose their kill thresholds quickly) and need a design sign-off ([open-decisions.md](open-decisions.md) D-19):

* Hex Wand: the 4-bolt unwarded body kill holds only within 349 u.
* Hex Wand: the unhooded one-shot headshot holds only within 349 u.
* Warden Wand: the 3-bolt unwarded body kill holds only within 191 u.
* Thunder Rod: the 2-bolt unwarded body kill holds only within 518 u.
* Hellfire Censer: the 1-blast unwarded body kill holds only within 82 u.
* Hellfire Censer: the unhooded one-shot headshot holds only within 374 u.
* Gale Staff: the 1-blast unwarded body kill holds only within 102 u.
* Gale Staff: the unhooded one-shot headshot holds only within 365 u.

## 7. Marked targets (+10% damage taken)

Hex Mark ([§9.5](../PROJECT_PLAN.md#95-archetypes)) makes the target take +10% damage for 4 s. The multiplier is applied to the raw damage before the ward. Rows where a breakpoint moves are flagged.

| Item | Chest, no ward | Marked | Chest, ward | Marked | Marked 1 head vs hood | Breakpoint? |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Hex Wand | 4 (0.450 s) | 4 (0.450 s) | 8 (1.050 s) | 7 (0.900 s) | no | **yes** |
| Warden Wand | 3 (0.340 s) | 3 (0.340 s) | 6 (0.850 s) | 6 (0.850 s) | no | no |
| Arcane Darts | 5 darts / 2 bursts (0.55 s) | 5 darts / 2 bursts (0.55 s) | 9 darts / 3 bursts (1.10 s) | 8 darts / 3 bursts (1.05 s) | no | **yes** |
| Hand Crossbow | 2 (1.600 s) | 2 (1.600 s) | 2 (1.600 s) | 2 (1.600 s) | kills | no |
| Thunder Rod | 2 (0.250 s) | 2 (0.250 s) | 2 (0.250 s) | 2 (0.250 s) | kills | no |
| Frostshard Staff | 4 (0.225 s) | 4 (0.225 s) | 7 (0.450 s) | 6 (0.375 s) | no | **yes** |
| Hellfire Censer | 1 blast (8/8 pellets) | 1 blast (7/8 pellets) | 2 blasts (0.85 s) | 2 blasts (0.85 s) | no | **yes** |
| Gale Staff | 1 blast (8/9 pellets) | 1 blast (7/9 pellets) | 2 blasts (0.90 s) | 2 blasts (0.90 s) | no | **yes** |
| Hunter's Longbow | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) | 2 (1.150 s) | kills | no |
| Stormcaller Staff | 3 (0.200 s) | 3 (0.200 s) | 4 (0.300 s) | 4 (0.300 s) | kills | no |
| Arcane Lancet | 4 (0.270 s) | 3 (0.180 s) | 5 (0.360 s) | 4 (0.270 s) | kills (new) | **yes** |
| Chain Lightning Tome | 12 ticks (0.55 s) | 11 ticks (0.50 s) | 14 ticks (0.65 s) | 13 ticks (0.60 s) | no | **yes** |
| Void Lance | 1 | 1 | 1 | 1 | kills | no |

## 8. Minions

Minions ([§9.11](../PROJECT_PLAN.md#911-minions-and-necromancy)) have no ward and **die to any headshot**, so only body hits are listed.

| Item | Skeleton (60 HP), chest | Thrall (150 HP), chest |
| --- | ---: | ---: |
| Dagger (slash) | 3 (0.800 s) | 6 (2.000 s) |
| Dagger (stab) | 1 | 3 (2.000 s) |
| Arming Sword (slash) | 2 (0.550 s) | 4 (1.650 s) |
| Arming Sword (overhead) | 1 | 2 (1.100 s) |
| Hex Wand | 3 (0.300 s) | 6 (0.750 s) |
| Warden Wand | 2 (0.170 s) | 5 (0.680 s) |
| Arcane Darts | 3 darts / 1 burst (0.10 s) | 8 darts / 3 bursts (1.05 s) |
| Hand Crossbow | 1 | 3 (3.200 s) |
| Thunder Rod | 1 | 3 (0.500 s) |
| Frostshard Staff | 3 (0.150 s) | 6 (0.375 s) |
| Hellfire Censer | 1 blast (5/8 pellets) | 2 blasts (0.85 s) |
| Gale Staff | 1 blast (5/9 pellets) | 2 blasts (0.90 s) |
| Hunter's Longbow | 1 | 2 (1.150 s) |
| Fireball Staff (direct) | 1 | 2 (1.000 s) |
| Stormcaller Staff | 2 (0.100 s) | 5 (0.400 s) |
| Arcane Lancet | 2 (0.090 s) | 5 (0.360 s) |
| Chain Lightning Tome | 7 ticks (0.30 s) | 17 ticks (0.80 s) |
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
| Fireball Staff (splash only) | 55 | 70% | 45 HP | 61.5 HP, 91.75 ward |
| Fireball Staff (greater splash) | 70 | 70% | 30 HP | 51 HP, 89.5 ward |
| Fireball Staff (direct) | 120 | 70% | dead | 16 HP, 82 ward |

| Field | Damage per second | Target | Time standing in the field to die |
| --- | ---: | ---: | ---: |
| Dragonfire only | 35 | No ward | 2.86 s |
| Dragonfire only | 35 | Ward | 5.72 s |
| Dragonfire + Burn | 39 | No ward | 2.58 s |
| Dragonfire + Burn | 39 | Ward | 5.14 s |

## 10. Balance targets check ([§9.15](../PROJECT_PLAN.md#915-balance-philosophy))

| # | Target | Computed | Verdict | Notes |
| --- | --- | --- | --- | --- |
| 1 | Stormcaller, unwarded body: 3 bolts, about 0.2 s | 3 bolts, 0.200 s at 0 u; 4 bolts beyond 1905 u | **PARTIAL** | Holds to 1905 u only: range falloff (0.98 per 500) makes it 4 bolts on long sightlines (typical max 3,000 u, §14.1). |
| 2 | Lancet, unwarded body: 4 bolts, about 0.27 s | 4 bolts, 0.270 s | **PASS** |  |
| 3 | One headshot kills (rifles, unwarded or Ward without Hood) | Stormcaller: 144 dmg, Lancet: 132 dmg | **PASS** |  |
| 4 | Stormcaller one-shots the head even through a Hood (Lancet does not) | Stormcaller 111.6 to health at 0 u, kills up to 2716 u; Lancet leaves 7.6 HP | **PARTIAL** | Holds to 2716 u only (falloff). With falloff 0.99 per 500 the hood one-shot holds to 5460 u. |
| 5 | Stormcaller, warded body: 4 bolts, about 0.3 s | 4 bolts, 0.300 s at 0 u; 5 bolts beyond 2716 u | **PARTIAL** | Holds to 2716 u only (falloff). |
| 6 | Lancet, warded body: 5 bolts, about 0.36 s | 5 bolts, 0.360 s | **PASS** |  |
| 7 | Frostshard, unwarded body: 4 shards, about 0.23 s | 4 shards, 0.225 s | **PASS** |  |
| 8 | Void Lance: one body shot kills unless hit in the legs | chest/arms/stomach kill in every ward state; legs deal 86.25 (no kill) | **PASS** |  |
| 9 | Longbow: headshot kills; two body shots | head kills in every ward state; chest needs 2 in every ward state; exceptions: stomach with no ward: 1 | **PARTIAL** | A stomach arrow deals 110 and one-shots unwarded targets. Accept (a reward for precise aim, like the Void Lance), or lower the Longbow to 79 damage (stomach 98.75) to make it strictly two body shots. |
| 10 | Fireball: direct hit plus splash kills unwarded; warded players need a follow-up | unwarded: dead; warded: 16 HP left | **PASS** |  |

**Summary:** 6 of 10 targets pass unconditionally. 3 hold only at close and medium range because of the Stormcaller's range falloff: its 3-bolt body kill ends at 1905 u and its hooded one-shot at 2716 u, both inside the 3,000 u typical sightline. Either accept this as intended long-range softening (and say so in §9.15), or change the falloff to 0.99 per 500 (3-bolt kill to 3829 u, hooded one-shot to 5460 u). Other partial or failed targets: #9 (see notes). These decisions are tracked in [open-decisions.md](open-decisions.md).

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

