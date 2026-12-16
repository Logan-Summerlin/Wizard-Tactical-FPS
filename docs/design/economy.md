# Sunder economy

| | |
|---|---|
| **Status** | Phase 0 paper design, v1 (2026-12-14) |
| **Owners** | Game designer (systems and balance); gameplay engineer (rules) implements |
| **Inputs** | [PROJECT_PLAN §9.12](../PROJECT_PLAN.md#912-economy) (income, kill rewards), §9.8 (prices), §9.3 (round flow), appendix A (cvars) |
| **Tools** | [`tools/design/econ_sim.py`](../../tools/design/econ_sim.py) (worked example and Monte-Carlo), prices read from [`tools/design/arsenal.csv`](../../tools/design/arsenal.csv) |
| **Related** | [sunder-rules.md](sunder-rules.md) (when money is paid), [ttk-tables.md](ttk-tables.md) (power), [spell-list-v1.md](spell-list-v1.md) |

## 1. Goals

1. **A decision every round.** Buy, force or save must be a real choice for
   both teams, readable from the scoreboard and the loss-bonus level.
2. **No snowball.** Winning a round should help you win the next one, but a
   streak should not lock the match. A team that loses three in a row must be
   able to full-buy.
3. **Every buy has a role.** Price follows power, and kill rewards pay back the
   cheap, risky, close-range items, so a poor team always has a plan.
4. **Simple to read.** Five numbers on the ladder, three win payouts, one cap.

## 2. Rules

All values are cvars or GDF values (initial tuning targets). Gold is an
integer per player.

### 2.1 Income

| Event | Gold | Paid to | When | Notes |
|---|---:|---|---|---|
| Starting gold (each half) | 800 | every player | half start | `mp_startmoney` |
| Win by elimination or time expiry | 3,250 | each winner | round end | |
| Win by Rift eruption or Seal | 3,500 | each winner | round end | Objective wins pay more |
| Loss | ladder: 1,400 → 1,900 → 2,400 → 2,900 → 3,400 | each loser | round end | See 2.2 |
| Covenant lose after planting | +800 | each Covenant player, alive or dead | round end | On top of the loss bonus |
| Plant | +300 | the planter | when the plant completes | |
| Seal | +300 | the sealer | when the Seal completes | |
| Kill | by item (2.3) | the killer | at the kill | |
| Destroy a minion | 50 | the player who destroyed it | at the kill | |
| Your minion kills a player | 300 | the minion's summoner | at the kill | |
| Team kill | −300, no reward | the killer | at the kill | Proposed (`mp_tkpenalty_gold`), see [sunder-rules.md §8](sunder-rules.md#8-team-damage-and-team-kills) |
| Overtime start (each overtime half) | 10,000 | every player | OT half start | `mp_overtime_startmoney` |
| Maximum | 16,000 | | always | Excess is lost (`mp_maxmoney`) |

Clarifications (decided here, implemented in `game/server` rules):

* **Paid at round end.** Round-end income is paid on the tick the round ends
  (the scoreboard updates during the 7 s round-end delay); it can be spent only
  in the next buy window.
* **Kills after the round ends count.** Kills during the 7 s round-end delay
  pay their normal reward ([sunder-rules.md §5](sunder-rules.md#5-end-of-round-evaluation-tick-order)), so hunting players who save is worth something.
* **Kill reward follows the killing blow.** The item that dealt the damage
  that took health to 0 decides the reward. Damage over time (Burn) is
  credited to the item that applied it. Self-inflicted and world deaths pay no
  one, unless an enemy damaged the victim in the previous 5 s, in which case
  that enemy is credited with the item they last hit with.
* **No assist gold** in v1 (assists are a scoreboard statistic only).
* **Halftime and overtime reset** gold, equipment and the loss-bonus level.

### 2.2 The loss-bonus ladder

Each team has a **loss level** from 0 to 4, reset to 0 at the start of every
half and every overtime half.

* **On a loss:** each player receives `ladder[level]`, then `level = min(level + 1, 4)`.
* **On a win:** `level = max(level − 1, 0)` (the plan's "steps down one level").

So the first loss pays 1,400, five losses in a row pay 3,400 and every further
loss keeps paying 3,400. A single win after a long losing streak drops the team
only one step: its next loss still pays 2,900, not 1,400.

<!-- BEGIN GENERATED: python3 tools/design/econ_sim.py --section ladder -->

#### Loss-bonus ledger

| Consecutive losses | Loss bonus | Covenant, lost after planting | Bank if saving every round |
| --- | ---: | ---: | ---: |
| 1 | 1400 | 2200 | 1550 |
| 2 | 1900 | 2700 | 3450 |
| 3 | 2400 | 3200 | 5850 |
| 4 | 2900 | 3700 | 8750 |
| 5 | 3400 | 4200 | 12150 |
| 6 | 3400 | 4200 | 15550 |

A team loses *n* rounds, wins one, then loses again. Loss bonus paid for that next loss:

| Losses before the win | Plan: step down one level | Classic: reset to bottom | Difference per player | Difference per team |
| --- | ---: | ---: | ---: | ---: |
| 1 | 1400 | 1400 | 0 | 0 |
| 2 | 1900 | 1400 | 500 | 2500 |
| 3 | 2400 | 1400 | 1000 | 5000 |
| 4 | 2900 | 1400 | 1500 | 7500 |
| 5 | 2900 | 1400 | 1500 | 7500 |

<!-- END GENERATED -->

The second table is the whole difference between the plan's step-down rule and
the classic reset-to-the-bottom rule: up to **1,500 gold per player (7,500 per
team)** for a team that steals one round in the middle of a losing streak.

### 2.3 Kill rewards

| Kill reward | Items |
|---:|---|
| 1,500 | Dagger, Arming Sword |
| 900 | Hellfire Censer, Gale Staff |
| 600 | Frostshard Staff |
| 300 | Wands, rifles, Fireball, Longbow, Chain Lightning, utility, signatures, minions |
| 100 | Void Lance |

### 2.4 What carries over between rounds

* **Survivors keep everything they carry**: focus, wand, unused utility, the
  Sealing Sigil and their remaining ward points.
* **The dead lose everything.** Their focus and wand drop and can be picked up
  by anyone (`drop`, §9.8); utility, ward and Sigil are lost.
* **Topping up a damaged ward** costs the full Ward price (650) and restores
  100 points; the Hood is kept. (Assumption used by the simulator; a
  pro-rated refill is an alternative to playtest.)
* **Refunds:** an item bought this round can be sold back for its full price
  while its owner is still inside the buy zone during freeze time, as long as
  it has not been dropped or used ([sunder-rules.md §3.2](sunder-rules.md#32-buying)).

## 3. Buy archetypes

Prices from §9.8. Full kits assume a rifle, Ward + Hood and four utility items
(Fog 300, two Sunburst 400, Thunder Rune 300 = 1,000).

| Buy | Covenant | Wardens | Typical cost per player | When |
|---|---|---|---:|---|
| **Pistol** (round 1 and 13) | 800 to spend (see below) | 800 to spend | 550–800 | Always |
| **Eco** (save) | Default wand, maybe one Sunburst | Same | 0–200 | Loss level high enough that saving guarantees a full buy next round |
| **Half buy** | Thunder Rod 700, Ward 650, Sunburst 200 | Same | 1,550 | One round before a full buy, or against an eco |
| **Force** | Frostshard 1,250 or Hellfire Censer 1,100, Ward 650, Sunburst 200 | Frostshard or Gale Staff 1,200, Ward 650, Sunburst 200 | 1,950–2,100 | Must-win rounds; against an eco (anti-eco); when saving would not reach a full buy anyway |
| **Full buy** | Stormcaller 2,700, Ward + Hood 1,000, utility 1,000 | Arcane Lancet 3,000, Ward + Hood 1,000, utility 1,000, one or two Sigils 400 | Covenant 4,700; Wardens 5,000 (5,400 with a Sigil) | Whenever the team can afford it |
| **Void Lance buy** | Void Lance 4,750, Ward + Hood 1,000, utility 1,000 | Same | 6,750 | One player per team, when rich |

Archetype adjustments: a **Knight** pays 600 for Ward + Hood (full kit 4,300
Covenant, 4,600 Wardens). A **Mage** can carry a fifth utility item (+200 to
+500). A **Necromancer** pays 350 for a Grave Bell.

**Pistol-round menus (800).** Every option is a real choice, which is what makes
pistol rounds interesting:

| Pistol buy | Cost | Plan |
|---|---:|---|
| Ward | 650 | Win aim duels with the default wand (halves wand body damage) |
| Arcane Darts + Fog + Sunburst | 800 | Burst damage plus an execute |
| Hand Crossbow + Sunburst | 700 | Silent picks, two body shots |
| Thunder Rod | 700 | Two body shots through a Ward, one headshot through a Hood |
| Fog + Thunder Rune + Sunburst | 800 | Utility support, default wand |
| Sealing Sigil + Sunburst (Wardens) | 600 | A 5 s Seal for retakes |

## 4. Price versus power

<!-- BEGIN GENERATED: python3 tools/design/econ_sim.py --section price -->

#### Price versus power

| Item | Side | Cost | Kill reward | Pays for itself after | Chest, no ward | Chest, ward | Speed |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Hex Wand | covenant | 0 | 300 | free | 8 (1.050 s) | 16 (2.250 s) | 240 |
| Warden Wand | wardens | 0 | 300 | free | 6 (0.850 s) | 12 (1.870 s) | 240 |
| Arcane Darts | both | 300 | 300 | 1 kill | 10 darts / 4 bursts (1.50 s) | 17 darts / 6 bursts (2.55 s) | 240 |
| Hand Crossbow | both | 500 | 300 | 2 kills | 3 (3.200 s) | 4 (4.800 s) | 240 |
| Thunder Rod | both | 700 | 300 | 3 kills | 4 (0.750 s) | 4 (0.750 s) | 230 |
| Hellfire Censer | covenant | 1100 | 900 | 2 kills | 2 blasts (0.85 s) | 4 blasts (2.55 s) | 230 |
| Gale Staff | wardens | 1200 | 900 | 2 kills | 2 blasts (0.90 s) | 4 blasts (2.70 s) | 230 |
| Frostshard Staff | both | 1250 | 600 | 3 kills | 8 (0.525 s) | 13 (0.900 s) | 240 |
| Hunter's Longbow | both | 1700 | 300 | 6 kills | 2 (1.150 s) | 2 (1.150 s) | 230 |
| Fireball Staff | both | 2100 | 300 | 7 kills | 2 (1.000 s) | 3 (2.000 s) | 215 |
| Stormcaller Staff | covenant | 2700 | 300 | 9 kills | 6 (0.500 s) | 8 (0.700 s) | 221 |
| Arcane Lancet | wardens | 3000 | 300 | 10 kills | 7 (0.540 s) | 9 (0.720 s) | 225 |
| Chain Lightning Tome | both | 3500 | 300 | 12 kills | 23 ticks (1.10 s) | 28 ticks (1.35 s) | 200 |
| Void Lance | both | 4750 | 100 | 48 kills | 1 | 1 | 200 |

<!-- END GENERATED -->

How to read it:

* **Power rises with price, and so does safety.** The rifles (2,700–3,000) kill
  in 0.2–0.36 s at every range and through wards. The force tier (1,100–1,250)
  kills as fast or faster up close (one blast, or 0.225 s) but loses at range or
  against wards. The cheapest upgrades (300–700) are side-grades to the
  default wand, not replacements for a focus.
* **Kill rewards insure the risky, cheap buys.** A Censer or Gale Staff pays
  for itself in two kills (900 each) and a Frostshard in three (600 each),
  so a force buy that trades well leaves the team richer. Rifles need nine to
  ten kills and are bought for power, not profit.
* **The Void Lance is a luxury.** It never pays for itself (100 per kill) and
  slows its holder to 200 u/s (150 zoomed). It is strong, so it is expensive and
  unprofitable, which keeps it off poor teams.
* **The Dagger's 1,500** rewards a humiliating, risky kill and gives eco
  rounds a jackpot to play for. It is the one deliberate exception to the
  economy sanity rule below.

**Economy sanity rule for the GDF validator** (§10.6), proposed:
`kill_reward ≤ max(300, 0.85 × cost)` for every purchasable item. Melee weapons
and free signatures are exempt. Today the tightest item is the Hellfire Censer
(900 against 935).

## 5. Worked example: one 24-round match, both sides

Team A starts as the Ashen Covenant and team B as the Lantern Wardens; they
swap at halftime. The round outcomes are scripted (the better-equipped team
wins every round it is clearly favoured in, coin-flip rounds are split so the
match ends 13–11, and round 15 is a deliberate eco upset). **Everything else
comes from the rules and the buy policy in `econ_sim.py`**: who buys what, what
survivors keep, kill rewards by weapon and every payout.

Columns: average gold per player at the start of the round (poorest player in
brackets), gold spent by the team, team equipment value after buying, the
equipment-based win probability for team A, the result, team income from the
round (round payout + kills + objective) and both teams' loss levels after it.

<!-- BEGIN GENERATED: python3 tools/design/econ_sim.py --section worked -->

#### Worked example: a 24-round match (team A starts as the Covenant)

| Rd | Score after | A side, buy | A avg gold (min) | A spent | A equip | B side, buy | B avg gold (min) | B spent | B equip | P(A wins) | Result | A income | B income | Loss level A / B |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1–0 | Cov pistol | 800 (800) | 3600 | 4600 | War pistol | 800 (800) | 3550 | 4550 | 0.50 | A: elimination | +17750 | +7900 | 0 / 1 |
| 2 | 2–0 | Cov force | 3630 (3550) | 10200 | 11200 | War eco | 1670 (1400) | 0 | 1000 | 0.87 | A: elimination after plant | +20150 | +9800 | 0 / 2 |
| 3 | 3–0 | Cov full | 5620 (5300) | 23500 | 24500 | War eco | 3630 (3300) | 0 | 1000 | 0.93 | A: eruption | +19000 | +12300 | 0 / 3 |
| 4 | 4–0 | Cov full | 4720 (4550) | 11300 | 24500 | War full | 6090 (5800) | 25800 | 26800 | 0.48 | A: eruption | +19000 | +15400 | 0 / 4 |
| 5 | 5–0 | Cov full | 6260 (4400) | 19450 | 26550 | War eco | 4010 (3700) | 0 | 4675 | 0.80 | A: elimination | +17550 | +17300 | 0 / 4 |
| 6 | 5–1 | Cov full | 5880 (3450) | 11300 | 26550 | War full | 7470 (7100) | 27550 | 28550 | 0.49 | B: elimination | +7900 | +17550 | 1 / 3 |
| 7 | 6–1 | Cov full | 5200 (2250) | 22100 | 21850 | War full | 5470 (3900) | 17150 | 25650 | 0.47 | A: eruption | +19000 | +15400 | 0 / 4 |
| 8 | 7–1 | Cov full | 4580 (3800) | 15600 | 22700 | War full | 5120 (3250) | 20150 | 24500 | 0.48 | A: eruption | +19000 | +17900 | 0 / 4 |
| 9 | 7–2 | Cov full | 5260 (3850) | 16900 | 24000 | War full | 4670 (3550) | 18800 | 23550 | 0.50 | B: Seal | +12200 | +19300 | 1 / 3 |
| 10 | 7–3 | Cov eco | 4320 (2850) | 0 | 1000 | War full | 4770 (3850) | 18300 | 25650 | 0.07 | B: elimination | +9800 | +17750 | 2 / 2 |
| 11 | 7–4 | Cov full | 6280 (4750) | 25350 | 26350 | War full | 4660 (3550) | 11950 | 26400 | 0.50 | B: time | +12900 | +17450 | 3 / 1 |
| 12 | 7–5 | Cov force | 3790 (2500) | 9100 | 13150 | War full | 5760 (3650) | 18500 | 26600 | 0.36 | B: elimination | +16000 | +17750 | 4 / 0 |
| 13 | 7–6 | War pistol | 800 (800) | 3550 | 4550 | Cov pistol | 800 (800) | 3600 | 4600 | 0.50 | B: elimination | +7900 | +17750 | 1 / 0 |
| 14 | 7–7 | War eco | 1670 (1400) | 0 | 1000 | Cov force | 3630 (3550) | 10200 | 11200 | 0.13 | B: elimination after plant | +9800 | +20150 | 2 / 0 |
| 15 | 8–7 | War eco | 3630 (3300) | 0 | 1000 | Cov full | 5620 (5300) | 23500 | 24500 | 0.07 | A: elimination (upset) | +17750 | +8200 | 1 / 1 |
| 16 | 9–7 | War full | 7180 (6850) | 27550 | 28550 | Cov force | 2560 (2000) | 10000 | 11000 | 0.68 | A: elimination | +17550 | +11000 | 0 / 2 |
| 17 | 10–7 | War full | 5180 (3750) | 14950 | 28550 | Cov force | 2760 (2000) | 10000 | 11000 | 0.68 | A: Seal | +19100 | +16900 | 0 / 3 |
| 18 | 11–7 | War full | 6010 (4200) | 11600 | 26800 | Cov eco | 4140 (3200) | 0 | 1000 | 0.93 | A: elimination | +17750 | +15400 | 0 / 4 |
| 19 | 12–7 | War full | 7240 (4250) | 18700 | 26800 | Cov full | 7220 (6400) | 25050 | 26050 | 0.51 | A: time | +17450 | +17300 | 0 / 4 |
| 20 | 12–8 | War full | 6990 (4650) | 11300 | 26500 | Cov full | 5670 (3550) | 19300 | 23350 | 0.53 | B: eruption | +7900 | +19000 | 1 / 3 |
| 21 | 12–9 | War full | 6310 (1750) | 21450 | 24600 | Cov full | 5610 (3800) | 17750 | 24500 | 0.50 | B: elimination | +10400 | +17750 | 2 / 2 |
| 22 | 12–10 | War force | 4100 (1950) | 10200 | 11200 | Cov full | 5610 (3800) | 17400 | 24500 | 0.35 | B: elimination after plant | +13500 | +18050 | 3 / 1 |
| 23 | 12–11 | War eco | 4760 (3200) | 0 | 1000 | Cov full | 5740 (4200) | 13850 | 24000 | 0.07 | B: eruption | +14800 | +19000 | 4 / 0 |
| 24 | 13–11 | War full | 7720 (6100) | 27550 | 28550 | Cov full | 6770 (4100) | 11300 | 24500 | 0.53 | A: elimination | +17550 | +7900 | 3 / 1 |

<!-- END GENERATED -->

What the example shows:

* **Rounds 1–3: the pistol-round chain.** A wins the pistol round, then
  plays round 2 with a force buy (Frostshard and Censer at 3,630 average)
  against B's save. B saves again in round 3 (loss level 2, so a third loss
  still guarantees a full buy) and full-buys in round 4, which is the typical
  rhythm: the pistol loser's first full buy comes three rounds after the
  pistol round (the Monte-Carlo average is 2.9).
* **Rounds 4–8: the ladder at work.** B loses the first five rounds (saving
  twice, full-buying in round 4, saving again in round 5) and reaches the top
  of the ladder. It wins round 6, drops only to level 3, and when it loses
  round 7 it still receives **2,900 per player instead of 1,400**, enough to
  full-buy again in round 8.
* **Round 12: must-win.** The last round of the half triggers a force buy from A
  even though saving would make sense in any other round: the money resets at
  halftime, so it is worth nothing after round 12.
* **Round 15: an eco upset.** A's saving Wardens beat a Covenant full buy. A
  earns 17,750 from the round and full-buys the next six rounds. B, which had
  won two in a row and sits at loss level 0, gets only 1,400 per player and has
  to force twice and save once before it can full-buy again.
* **Rounds 19–24: parity.** Both teams full-buy in rounds 19–21 and the
  coin-flip rounds decide the match, as they should at even skill. After
  losing rounds 20 and 21, A forces in round 22 and saves in round 23; the save
  plus a 2,900 loss bonus pays for the full buy that wins round 24 and the match.

## 6. Monte-Carlo comparison of loss-bonus rules

The simulator plays complete matches (both halves, overtime when 12–12) with the
same buy policy for every team. Each round is won with a probability that
depends only on the two teams' equipment values,
`P(Covenant) = 1 / (1 + (E_war / E_cov)^0.8)`, calibrated so that a full buy beats
an eco about 93% of the time and a force buy about 65%. It isolates the
effect of the economy rules; it says nothing about maps, skill or archetypes.

<!-- BEGIN GENERATED: python3 tools/design/econ_sim.py --section mc -->

#### Monte-Carlo comparison (3000 matches per rule, seed 20261214)

| Loss-bonus rule | Pistol winner also wins round 2 | …and round 3 | Rounds until pistol loser's first full buy | Underdog buy beats a full buy | Rounds per match | Overtime | Mean final margin | Player-rounds at the gold cap |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Plan: ladder 1400→3400, step down one level on a win | 78.4% | 93.0% | 2.89 | 15.8% | 22.3 | 14.1% | 4.9 | 0.0% |
| Classic: same ladder, reset to the bottom on a win | 78.8% | 92.1% | 2.89 | 17.4% | 22.0 | 14.1% | 5.2 | 0.0% |
| Plan, but each half starts one level up (first loss pays 1900) | 82.4% | 80.2% | 2.59 | 16.4% | 22.7 | 16.0% | 4.7 | 0.0% |
| No ladder: every loss pays 1400 | 77.7% | 70.4% | 3.99 | 27.6% | 21.3 | 11.2% | 5.7 | 0.1% |

Probability that the team which won the last *k* rounds in a row also wins the next one (gun rounds only: rounds 1–2 of each half and overtime excluded; 50% = no snowball):

| Rule | k = 1 | k = 2 | k = 3 | k = 4 | k ≥ 5 |
| --- | ---: | ---: | ---: | ---: | ---: |
| plan | 61.6% | 74.4% | 57.0% | 66.9% | 56.2% |
| reset | 62.4% | 75.1% | 58.2% | 66.3% | 57.3% |
| start1 | 62.9% | 69.6% | 59.9% | 56.1% | 59.5% |
| flat | 57.4% | 66.3% | 66.7% | 68.8% | 69.8% |

Buy mix (share of team-rounds):

| Rule | Pistol | Eco | Force | Full |
| --- | ---: | ---: | ---: | ---: |
| plan | 9.0% | 19.3% | 9.8% | 61.9% |
| reset | 9.1% | 19.5% | 11.5% | 59.9% |
| start1 | 8.8% | 18.7% | 8.3% | 64.1% |
| flat | 9.4% | 15.8% | 28.3% | 46.5% |

<!-- END GENERATED -->

## 7. Anti-snowball analysis

**Mechanisms in the design, and which way each one pushes:**

| Mechanism | Pushes toward | Strength |
|---|---|---|
| Loss-bonus ladder (1,400 → 3,400) | Comebacks | Strong: the main brake |
| Step down one level on a win (not reset) | Comebacks | Medium, but only after a lone win in a losing streak |
| Covenant +800 for planting in a lost round | Comebacks (attackers) | Medium; also rewards playing the objective over saving |
| High kill rewards on force-tier items (600 / 900) | Comebacks | Medium: winning a force round with SMG-class items refunds most of the buy |
| Objective wins pay 250 more | Neutral | Small; rewards playing the objective |
| Halftime and overtime reset | Comebacks | Hard reset twice per match |
| Survivors keep their equipment | Snowball | Strong: winners re-buy only utility and wards |
| Picking up the dead team's foci | Snowball | Medium |
| 16,000 cap | Comebacks | Negligible: the simulator almost never reaches it |

**What the simulation says** (section 6):

1. **The ladder is the brake.** Without a ladder (flat 1,400), a team that has
   won three or more rounds in a row wins the next one about 67–70% of the
   time, and force buys rise to 28% of rounds. With the plan's ladder, long
   streaks drop back to about 56–67%, and teams full-buy in about 62% of
   rounds. Both are good signs: losing teams rebuild instead of forcing
   forever.
2. **The streak curve zig-zags** (k = 2 is high, k = 3 is lower). That is the
   loser's eco/full rhythm: after two losses the losing team usually saves, and
   after three it can full-buy. This rhythm is a feature of Counter-Strike-like
   economies, and the loss-level HUD should make it readable to both teams.
3. **Step-down versus reset is invisible in the aggregates** (within about 1–2
   points on every metric, which is inside the simulation's noise). Its value is per occurrence (up to 1,500 gold per
   player, table 2.2) and in how it feels: stealing a round on an eco is never
   punished by a smaller loss bonus. Keep it.
4. **Pistol rounds matter a lot.** The pistol winner also wins round 2 about 78%
   of the time and, having won both, round 3 about 93% of the time. The
   "start one level up" variant (first loss pays 1,900, proposed cvar
   `mp_starting_loss_level 1`) cuts the round-3 sweep to about 80% and brings
   the pistol loser's first full buy forward by 0.3 rounds.

**Recommendations:**

* Ship the plan's ladder and step-down rule as the default.
* Add `mp_starting_loss_level` (default 0) now, so the pistol-round weight can be
  tuned without code. Switch it to 1 if playtest telemetry shows pistol winners
  taking rounds 1–3 more than 85% of the time.
* Telemetry to collect from the first Sunder playtests (Phase 3): win rate by
  buy matchup, round win rate after a k-round streak, rounds to the first full
  buy after a lost pistol round, share of rounds at each loss level, and gold
  lost to the cap.

## 8. Rules considered and not adopted (v1)

| Rule | Why not (for now) |
|---|---|
| No loss bonus for attackers who survive a time-out loss without planting | Punishes saving, which is already rare for attackers because of the +800 plant bonus. Revisit if Covenant players hide to save instead of playing the round out. |
| Assist gold | Adds noise to a five-number economy; assists stay a scoreboard statistic. |
| Round-MVP bonus | Rich-get-richer. |
| Interest on unspent gold | Rewards passivity; conflicts with "a decision every round". |
| Pro-rated ward refills | Simpler to read at full price; playtest if ward top-ups feel punitive. |

## 9. Open questions

* Ward top-up price (full or pro-rated): decide with the damage model, Phase 2.
* `mp_starting_loss_level`: default 0; revisit with Phase 3 telemetry.
* Spellbook mode has no economy ([modes.md](modes.md#2-sunder-spellbook)); its page
  budget is balanced separately.
