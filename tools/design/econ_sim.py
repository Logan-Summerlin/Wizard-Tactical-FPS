#!/usr/bin/env python3
"""Sunder economy simulator (PROJECT_PLAN section 9.12).

Simulates the round economy of 5v5 Sunder matches: per-player gold, buys,
kept equipment, kill rewards, plant/seal rewards and the loss-bonus ladder,
for both sides, through halftime and overtime. Two outputs:

  1. A scripted 24-round worked example (fixed outcomes, real buy policy),
     showing both teams on both sides round by round.
  2. A deterministic Monte-Carlo study comparing loss-bonus rule variants
     (anti-snowball analysis), using a deliberately simple win model in which
     the round winner depends only on the two teams' equipment values.

The win model is a toy: it isolates the effect of the economy rules. It says
nothing about map, skill or archetype balance. Item prices and kill rewards
are read from tools/design/arsenal.csv.

Deterministic: a SplitMix64 generator (identical on every Python version and
platform) seeded from --seed. Standard library only.

    python3 tools/design/econ_sim.py [--matches 3000] [--seed 20261214]
"""
from __future__ import annotations

import argparse
import csv
import io
import math
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent

# --- Rules (PROJECT_PLAN 9.3, 9.12, appendix A) -------------------------------
START_GOLD = 800
MAX_GOLD = 16000
WIN_ELIM = 3250          # elimination or time expiry
WIN_OBJECTIVE = 3500     # Rift eruption or Seal
LOSS_LADDER = [1400, 1900, 2400, 2900, 3400]
PLANT_LOSS_BONUS = 800   # Covenant lose after planting, each
PLANT_REWARD = 300       # to the planter
SEAL_REWARD = 300        # to the sealer
OT_START_GOLD = 10000
HALF_ROUNDS = 12
WIN_ROUNDS = 13
OT_HALF = 3
TEAM_SIZE = 5


# --- Deterministic RNG -----------------------------------------------------------

class SplitMix64:
    MASK = (1 << 64) - 1

    def __init__(self, seed: int) -> None:
        self.state = seed & self.MASK

    def next_u64(self) -> int:
        self.state = (self.state + 0x9E3779B97F4A7C15) & self.MASK
        z = self.state
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & self.MASK
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & self.MASK
        return z ^ (z >> 31)

    def random(self) -> float:
        return (self.next_u64() >> 11) * (1.0 / (1 << 53))

    def below(self, n: int) -> int:
        return self.next_u64() % n

    def binomial(self, n: int, p: float) -> int:
        return sum(1 for _ in range(n) if self.random() < p)

    def sample(self, seq: list, k: int) -> list:
        pool = list(seq)
        out = []
        for _ in range(min(k, len(pool))):
            out.append(pool.pop(self.below(len(pool))))
        return out


# --- Items ---------------------------------------------------------------------

def load_items() -> dict[str, dict]:
    with open(HERE / "arsenal.csv", newline="", encoding="utf-8") as fh:
        rows = list(csv.DictReader(io.StringIO("".join(l for l in fh if not l.startswith("#")))))
    items: dict[str, dict] = {}
    for r in rows:
        items.setdefault(r["item_id"], {"cost": int(r["cost"]), "reward": int(r["kill_reward"]),
                                        "name": r["name"], "side": r["side"]})
    return items


ITEMS = load_items()


def cost(item: str) -> int:
    return ITEMS[item]["cost"]


def reward(item: str) -> int:
    return ITEMS[item]["reward"]


RIFLE = {"covenant": "stormcaller_staff", "wardens": "arcane_lancet"}
FORCE = {"covenant": ["frostshard_staff", "hellfire_censer"], "wardens": ["frostshard_staff", "gale_staff"]}
DEFAULT_WAND = {"covenant": "hex_wand", "wardens": "warden_wand"}
UTILITY_ORDER = ["fog_scroll", "sunburst_rune", "thunder_rune", "sunburst_rune"]
FULL_UTILITY = sum(cost(u) for u in UTILITY_ORDER)
HOOD_UPGRADE = 350
SNIPER_SLOT = 4


@dataclass
class Player:
    idx: int
    money: int = START_GOLD
    primary: str | None = None
    wand: str | None = None          # None = default wand
    ward: float = 0.0
    hood: bool = False
    utility: list[str] = field(default_factory=list)
    sigil: bool = False

    def strip(self) -> None:
        self.primary, self.wand, self.ward, self.hood, self.utility, self.sigil = None, None, 0.0, False, [], False

    def weapon(self, side: str) -> str:
        return self.primary or self.wand or DEFAULT_WAND[side]

    def equipment_value(self) -> int:
        v = 200                                    # dagger and default wand
        v += cost(self.primary) if self.primary else 0
        v += cost(self.wand) if self.wand else 0
        v += int(self.ward / 100.0 * cost("ward")) + (HOOD_UPGRADE if self.hood else 0)
        v += sum(cost(u) for u in self.utility) + (cost("sealing_sigil") if self.sigil else 0)
        return v


def full_kit_cost(p: Player, side: str) -> int:
    need = 0
    if p.primary not in (RIFLE[side], "void_lance"):
        need += cost(RIFLE[side])
    if p.ward < 60:
        need += cost("ward_hood") if not p.hood else cost("ward")
    elif not p.hood:
        need += HOOD_UPGRADE
    need += FULL_UTILITY
    return need


@dataclass
class Team:
    name: str
    side: str
    players: list[Player] = field(default_factory=lambda: [Player(i) for i in range(TEAM_SIZE)])
    level: int = 0                 # loss-bonus ladder index for the next loss
    score: int = 0
    last_plan: str = ""

    def money(self) -> int:
        return sum(p.money for p in self.players)

    def avg_money(self) -> float:
        return self.money() / TEAM_SIZE

    def equipment(self) -> int:
        return sum(p.equipment_value() for p in self.players)

    def reset_half(self, gold: int, start_level: int) -> None:
        for p in self.players:
            p.money = gold
            p.strip()
        self.level = start_level


# --- Buy policy ----------------------------------------------------------------

def spend(p: Player, amount: int) -> bool:
    if p.money >= amount:
        p.money -= amount
        return True
    return False


def buy_armor(p: Player) -> None:
    if p.ward < 60:
        if not p.hood and spend(p, cost("ward_hood")):
            p.ward, p.hood = 100.0, True
        elif spend(p, cost("ward")):
            p.ward = 100.0
    elif not p.hood and spend(p, HOOD_UPGRADE):
        p.hood = True


def buy_utility(p: Player, order: list[str]) -> None:
    for u in order:
        if len(p.utility) < 4 and spend(p, cost(u)):
            p.utility.append(u)


def buy_pistol(p: Player, side: str) -> None:
    menus = {
        0: ["sealing_sigil", "sunburst_rune"] if side == "wardens" else ["ward"],
        1: ["ward"],
        2: ["arcane_darts", "fog_scroll", "sunburst_rune"],
        3: ["thunder_rod"],
        4: ["fog_scroll", "thunder_rune", "sunburst_rune"],
    }
    for it in menus[p.idx]:
        if not spend(p, cost(it)):
            continue
        if it == "ward":
            p.ward = 100.0
        elif it == "sealing_sigil":
            p.sigil = True
        elif it in ("arcane_darts", "thunder_rod", "hand_crossbow"):
            p.wand = it
        else:
            p.utility.append(it)


def buy_force(p: Player, side: str) -> None:
    if p.primary is None:
        choice = FORCE[side][p.idx % 2]
        if spend(p, cost(choice)):
            p.primary = choice
        elif p.wand is None:
            for w in ("thunder_rod", "hand_crossbow", "arcane_darts"):
                if spend(p, cost(w)):
                    p.wand = w
                    break
    if p.ward < 60 and spend(p, cost("ward")):
        p.ward = 100.0
    buy_utility(p, ["sunburst_rune"])


def buy_full(p: Player, side: str) -> None:
    if p.primary not in (RIFLE[side], "void_lance"):
        sniper_budget = cost("void_lance") + cost("ward_hood") + 500
        if p.idx == SNIPER_SLOT and p.money >= sniper_budget and spend(p, cost("void_lance")):
            p.primary = "void_lance"
        elif spend(p, cost(RIFLE[side])):
            p.primary = RIFLE[side]
        elif p.primary is None:
            buy_force(p, side)
            return
    buy_armor(p)
    buy_utility(p, UTILITY_ORDER)
    if side == "wardens" and p.idx in (0, 1) and not p.sigil and spend(p, cost("sealing_sigil")):
        p.sigil = True


def team_drops(team: Team) -> int:
    """Rich players buy a rifle for teammates without one (CS-style drops)."""
    drops = 0
    rifle = RIFLE[team.side]
    for poor in sorted(team.players, key=lambda q: q.money):
        if poor.primary in (rifle, "void_lance"):
            continue
        donors = [d for d in team.players if d is not poor and d.money >= cost(rifle) + 1000]
        if not donors:
            break
        donor = max(donors, key=lambda d: d.money)
        donor.money -= cost(rifle)
        poor.primary = rifle
        drops += 1
    return drops


def choose_plan(team: Team, opp: Team, pistol: bool, must_win: bool, ladder: list[int]) -> str:
    if pistol:
        return "pistol"
    need = sum(full_kit_cost(p, team.side) for p in team.players)
    affordable = sum(1 for p in team.players if p.money >= full_kit_cost(p, team.side))
    if team.money() >= need and affordable >= 3:
        return "full"
    if affordable >= 4:
        return "full"
    # Opponent likely saving (low loss level and few kept rifles): punish with an anti-eco buy.
    if opp.last_plan in ("eco", "pistol") and opp.avg_money() < 2500 and team.avg_money() >= 2000:
        return "force"
    next_loss = ladder[min(team.level, len(ladder) - 1)]
    after_save = sum(1 for p in team.players if p.money + next_loss >= full_kit_cost(p, team.side))
    if after_save >= 4 and not must_win:
        return "eco"
    if must_win or team.avg_money() >= 2400:
        return "force"
    return "eco"


def execute_plan(team: Team, plan: str) -> int:
    before = team.money()
    for p in team.players:
        if plan == "pistol":
            buy_pistol(p, team.side)
        elif plan == "force":
            buy_force(p, team.side)
        elif plan == "full":
            buy_full(p, team.side)
    if plan == "full":
        team_drops(team)
        for p in team.players:      # spend what is left after a drop on armour and utility
            buy_armor(p)
            buy_utility(p, UTILITY_ORDER)
    team.last_plan = plan
    return before - team.money()


# --- Round resolution ------------------------------------------------------------

@dataclass
class Outcome:
    winner: str                    # "cov" or "war"
    kind: str                      # elim | time | erupt | seal | elim_post
    planted: bool
    winner_alive: int
    loser_alive: int


@dataclass
class RoundLog:
    number: int
    plans: dict
    start_avg: dict
    start_min: dict
    spent: dict
    equip: dict
    p_cov: float
    outcome: Outcome
    income: dict
    detail: dict
    level_after: dict
    score: tuple
    a_side: str = "cov"            # side played by team A this round
    capped: int = 0                # players (both teams) starting the round at the gold cap


def win_probability(cov_equip: int, war_equip: int, k: float = 0.8) -> float:
    return 1.0 / (1.0 + math.exp(-k * math.log(cov_equip / war_equip)))


def random_outcome(rng: SplitMix64, p_cov: float, cov_plan: str, war_plan: str) -> Outcome:
    cov_wins = rng.random() < p_cov
    advantage = p_cov if cov_wins else 1.0 - p_cov
    p_survive = min(0.85, max(0.1, 0.25 + 0.5 * (advantage - 0.5) + 0.15))
    w_alive = 1 + rng.binomial(TEAM_SIZE - 1, p_survive)
    if cov_wins:
        planted = rng.random() < 0.65
        if planted:
            kind = "erupt" if rng.random() < 0.5 else "elim_post"
        else:
            kind = "elim"
        saving = war_plan in ("eco", "pistol") and kind == "erupt"
        l_alive = rng.binomial(2, 0.6 if saving else 0.3) if kind == "erupt" else 0
    else:
        planted = rng.random() < 0.35
        if planted:
            kind = "seal"
            l_alive = 0 if rng.random() < 0.8 else 1
        else:
            kind = "time" if rng.random() < 0.2 else "elim"
            l_alive = rng.binomial(2, 0.5) if kind == "time" else 0
    return Outcome("cov" if cov_wins else "war", kind, planted, w_alive, l_alive)


def resolve(teams: dict, out: Outcome, rng: SplitMix64 | None, ladder: list[int], ladder_rule: str,
            pick=None) -> tuple[dict, dict]:
    """Applies deaths, kill rewards, objective rewards and round income.
    `pick(team_key, role, n)` chooses player indices deterministically for scripted rounds."""
    win_key = out.winner
    lose_key = "war" if win_key == "cov" else "cov"
    win, lose = teams[win_key], teams[lose_key]
    detail = {k: {"kills": 0, "kill_gold": 0, "objective": 0, "round": 0} for k in teams}

    def choose(key: str, role: str, n: int) -> list[int]:
        if pick is not None:
            return pick(key, role, n)
        return rng.sample(list(range(TEAM_SIZE)), n)

    w_dead = choose(win_key, "dead", TEAM_SIZE - out.winner_alive)
    l_dead = choose(lose_key, "dead", TEAM_SIZE - out.loser_alive)
    # Kill rewards: each death is credited to a player of the other team.
    for killer_key, victims in ((win_key, l_dead), (lose_key, w_dead)):
        killers = choose(killer_key, "killer", len(victims))
        for k in killers:
            p = teams[killer_key].players[k]
            gold = reward(p.weapon(teams[killer_key].side))
            p.money = min(MAX_GOLD, p.money + gold)
            detail[killer_key]["kills"] += 1
            detail[killer_key]["kill_gold"] += gold
    # Objective rewards.
    cov, war = teams["cov"], teams["war"]
    if out.planted:
        planter = cov.players[choose("cov", "planter", 1)[0]]
        planter.money = min(MAX_GOLD, planter.money + PLANT_REWARD)
        detail["cov"]["objective"] += PLANT_REWARD
    if out.kind == "seal":
        alive = [i for i in range(TEAM_SIZE) if i not in w_dead] or [0]
        sealer = war.players[alive[0]]
        sealer.money = min(MAX_GOLD, sealer.money + SEAL_REWARD)
        detail["war"]["objective"] += SEAL_REWARD
    # Deaths strip equipment; survivors keep their focus and wand, used utility and take ward damage.
    for team, dead in ((win, w_dead), (lose, l_dead)):
        for i, p in enumerate(team.players):
            if i in dead:
                p.strip()
            else:
                p.utility = []
                p.ward = min(p.ward, 50.0) if p.ward > 0 else 0.0
    # Round income.
    win_gold = WIN_OBJECTIVE if out.kind in ("erupt", "seal") else WIN_ELIM
    loss_gold = ladder[min(lose.level, len(ladder) - 1)]
    plant_bonus = PLANT_LOSS_BONUS if (lose_key == "cov" and out.planted) else 0
    for p in win.players:
        p.money = min(MAX_GOLD, p.money + win_gold)
    for p in lose.players:
        p.money = min(MAX_GOLD, p.money + loss_gold + plant_bonus)
    detail[win_key]["round"] = win_gold * TEAM_SIZE
    detail[lose_key]["round"] = (loss_gold + plant_bonus) * TEAM_SIZE
    lose.level = min(lose.level + 1, len(ladder) - 1)
    if ladder_rule == "reset":
        win.level = 0
    else:
        win.level = max(win.level - 1, 0)
    win.score += 1
    income = {k: detail[k]["kill_gold"] + detail[k]["objective"] + detail[k]["round"] for k in teams}
    return income, detail


# --- Match driver ----------------------------------------------------------------

@dataclass
class Variant:
    key: str
    label: str
    ladder: list[int]
    rule: str                      # "step" (step down one level on a win) or "reset"
    start_level: int = 0


VARIANTS = [
    Variant("plan", "Plan: ladder 1400→3400, step down one level on a win", LOSS_LADDER, "step"),
    Variant("reset", "Classic: same ladder, reset to the bottom on a win", LOSS_LADDER, "reset"),
    Variant("start1", "Plan, but each half starts one level up (first loss pays 1900)", LOSS_LADDER, "step", 1),
    Variant("flat", "No ladder: every loss pays 1400", [1400], "step"),
]


def play_match(rng: SplitMix64 | None, variant: Variant, script: list[Outcome] | None = None, pick=None,
               max_overtimes: int = 20):
    """Plays one match. Regulation: MR12, first to 13. At 12-12, overtimes of
    2 x 3 rounds with 10,000 gold; the first team to win 4 rounds of an
    overtime wins, 3-3 starts another overtime. Sides swap at every half."""
    teams = {"A": Team("A", "covenant"), "B": Team("B", "wardens")}
    logs: list[RoundLog] = []
    rnd = 0
    while True:
        rnd += 1
        regulation = rnd <= 2 * HALF_ROUNDS
        if regulation:
            first_of_half = (rnd - 1) % HALF_ROUNDS == 0
            swap = rnd == HALF_ROUNDS + 1
            target = WIN_ROUNDS
            gold = START_GOLD
        else:
            ot_round = (rnd - 2 * HALF_ROUNDS - 1) % (2 * OT_HALF)
            ot_index = (rnd - 2 * HALF_ROUNDS - 1) // (2 * OT_HALF)
            if ot_index >= max_overtimes:
                break
            first_of_half = ot_round in (0, OT_HALF)
            swap = ot_round == OT_HALF          # sides are kept at the start of overtime (sunder-rules.md)
            target = HALF_ROUNDS + OT_HALF * ot_index + OT_HALF + 1   # 16, 19, 22, ...
            gold = OT_START_GOLD
        if swap:
            for t in teams.values():
                t.side = "wardens" if t.side == "covenant" else "covenant"
        if first_of_half:
            for t in teams.values():
                t.reset_half(gold, variant.start_level if regulation else 0)
        if script is not None and rnd > len(script):
            break
        cov = teams["A"] if teams["A"].side == "covenant" else teams["B"]
        war = teams["B"] if cov is teams["A"] else teams["A"]
        pistol = regulation and first_of_half
        last_of_half = regulation and rnd % HALF_ROUNDS == 0
        plans, start_avg, start_min, spent = {}, {}, {}, {}
        capped = sum(1 for t in (cov, war) for p in t.players if p.money >= MAX_GOLD)
        for key, t, o in (("cov", cov, war), ("war", war, cov)):
            must = o.score == target - 1 or last_of_half
            start_avg[key] = t.avg_money()
            start_min[key] = min(p.money for p in t.players)
            plans[key] = choose_plan(t, o, pistol, must, variant.ladder)
        for key, t in (("cov", cov), ("war", war)):
            spent[key] = execute_plan(t, plans[key])
        equip = {"cov": cov.equipment(), "war": war.equipment()}
        p_cov = win_probability(equip["cov"], equip["war"])
        if script is not None:
            spec = script[rnd - 1]
            out = Outcome("cov" if spec.winner == cov.name else "war", spec.kind, spec.planted,
                          spec.winner_alive, spec.loser_alive)
        else:
            out = random_outcome(rng, p_cov, plans["cov"], plans["war"])
        picker = (lambda key, role, n, _r=rnd: pick(key, role, n, _r)) if pick else None
        income, detail = resolve({"cov": cov, "war": war}, out, rng, variant.ladder, variant.rule, picker)
        a_side = "cov" if teams["A"] is cov else "war"
        logs.append(RoundLog(rnd, plans, start_avg, start_min, spent, equip, p_cov, out, income, detail,
                             {"cov": cov.level, "war": war.level}, (teams["A"].score, teams["B"].score), a_side,
                             capped))
        if max(teams["A"].score, teams["B"].score) >= target:
            break
    return teams, logs


# --- Worked example ------------------------------------------------------------

def O(winner: str, kind: str, planted: bool, wa: int, la: int) -> Outcome:
    return Outcome(winner, kind, planted, wa, la)


# Team A starts as the Ashen Covenant (attackers), team B as the Lantern Wardens.
# Each entry: winning team, end type, Rift Seed planted, winners alive, losers alive.
WORKED_SCRIPT = [
    # Outcomes were chosen by replaying the buy policy: the better-equipped team wins
    # every round it is clearly favoured in (P > 0.65), coin-flip rounds are split so the
    # match ends 13-11, and round 15 is one deliberate eco upset (marked in the table).
    O("A", "elim", False, 2, 0),       # 1  pistol
    O("A", "elim_post", True, 4, 0),   # 2  A anti-eco against B's save
    O("A", "erupt", True, 4, 1),       # 3
    O("A", "erupt", True, 2, 1),       # 4
    O("A", "elim", False, 4, 0),       # 5
    O("B", "elim", False, 2, 0),       # 6  B breaks the streak
    O("A", "erupt", True, 2, 1),       # 7
    O("A", "erupt", True, 2, 1),       # 8
    O("B", "seal", True, 2, 0),        # 9
    O("B", "elim", False, 4, 0),       # 10
    O("B", "time", False, 2, 1),       # 11
    O("B", "elim", False, 3, 0),       # 12 halftime: A 7 - B 5
    O("B", "elim", False, 2, 0),       # 13 pistol, sides swapped
    O("B", "elim_post", True, 4, 0),   # 14
    O("A", "elim", False, 1, 0),       # 15 eco upset: the saving Wardens win
    O("A", "elim", False, 3, 0),       # 16
    O("A", "seal", True, 4, 0),        # 17
    O("A", "elim", False, 2, 0),       # 18
    O("A", "time", False, 4, 1),       # 19
    O("B", "erupt", True, 2, 1),       # 20
    O("B", "elim", False, 2, 0),       # 21
    O("B", "elim_post", True, 3, 0),   # 22
    O("B", "erupt", True, 4, 1),       # 23 11 - 12
    O("A", "elim", False, 2, 0),       # 24 A wins 13 - 11
]


def worked_pick(key: str, role: str, n: int, rnd: int) -> list[int]:
    # Deterministic, readable choices: deaths and kills rotate through the roster.
    base = (rnd * 2 + (0 if role == "dead" else 3)) % TEAM_SIZE
    return [(base + i) % TEAM_SIZE for i in range(n)]


PLAN_LABEL = {"pistol": "pistol", "eco": "eco", "force": "force", "full": "full"}
KIND_LABEL = {"elim": "elimination", "time": "time", "erupt": "eruption", "seal": "Seal",
              "elim_post": "elimination after plant"}


def table(header, rows, align=None):
    align = align or ["l"] + ["r"] * (len(header) - 1)
    sep = ["---:" if a == "r" else "---" for a in align]
    lines = ["| " + " | ".join(header) + " |", "| " + " | ".join(sep) + " |"]
    lines += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return "\n".join(lines)


def render_worked() -> str:
    teams, logs = play_match(None, VARIANTS[0], WORKED_SCRIPT, worked_pick)
    rows = []
    for lg in logs:
        a_side = lg.a_side
        b_side = "war" if a_side == "cov" else "cov"
        o = lg.outcome
        win_team = "A" if o.winner == a_side else "B"
        p_a = lg.p_cov if a_side == "cov" else 1 - lg.p_cov
        upset = (p_a < 0.35 and win_team == "A") or (p_a > 0.65 and win_team == "B")
        rows.append([
            lg.number,
            f"{lg.score[0]}–{lg.score[1]}",
            f"{'Cov' if a_side == 'cov' else 'War'} {PLAN_LABEL[lg.plans[a_side]]}",
            f"{lg.start_avg[a_side]:.0f} ({lg.start_min[a_side]})",
            f"{lg.spent[a_side]}",
            f"{lg.equip[a_side]}",
            f"{'Cov' if b_side == 'cov' else 'War'} {PLAN_LABEL[lg.plans[b_side]]}",
            f"{lg.start_avg[b_side]:.0f} ({lg.start_min[b_side]})",
            f"{lg.spent[b_side]}",
            f"{lg.equip[b_side]}",
            f"{p_a:.2f}",
            f"{win_team}: {KIND_LABEL[o.kind]}" + (" (upset)" if upset else ""),
            f"+{lg.income[a_side]}",
            f"+{lg.income[b_side]}",
            f"{lg.level_after[a_side]} / {lg.level_after[b_side]}",
        ])
    hdr = ["Rd", "Score after", "A side, buy", "A avg gold (min)", "A spent", "A equip", "B side, buy",
           "B avg gold (min)", "B spent", "B equip", "P(A wins)", "Result", "A income", "B income",
           "Loss level A / B"]
    return table(hdr, rows)


# --- Monte Carlo ------------------------------------------------------------------

@dataclass
class Stats:
    matches: int = 0
    rounds: int = 0
    overtime: int = 0
    pistol_win_r2: int = 0
    pistol_win_r2_n: int = 0
    pistol_win_r3: int = 0
    pistol_win_r3_n: int = 0
    first_full: list = field(default_factory=list)
    streak_win: dict = field(default_factory=lambda: {k: [0, 0] for k in range(1, 6)})
    plans: dict = field(default_factory=lambda: {k: 0 for k in ("pistol", "eco", "force", "full")})
    capped: int = 0                # player-rounds that start at the gold cap
    player_rounds: int = 0
    upsets: list = field(default_factory=lambda: [0, 0])     # eco/force team beats a full-buy team
    margins: list = field(default_factory=list)


def analyse(stats: Stats, teams, logs) -> None:
    stats.matches += 1
    stats.rounds += len(logs)
    if len(logs) > 2 * HALF_ROUNDS:
        stats.overtime += 1
    a, b = teams["A"].score, teams["B"].score
    stats.margins.append(abs(a - b))
    # Winners by team name.
    winners = []
    for lg in logs:
        a_side = lg.a_side
        winners.append("A" if lg.outcome.winner == a_side else "B")
        for side in ("cov", "war"):
            stats.plans[lg.plans[side]] += 1
        plans = lg.plans
        if {"full"} & set(plans.values()) and len(set(plans.values())) == 2 and "pistol" not in plans.values():
            full_side = "cov" if plans["cov"] == "full" else "war"
            stats.upsets[1] += 1
            if lg.outcome.winner != full_side:
                stats.upsets[0] += 1
    for half_start in (1, HALF_ROUNDS + 1):
        idx = half_start - 1
        if len(logs) <= idx + 2:
            continue
        pw = winners[idx]
        stats.pistol_win_r2_n += 1
        stats.pistol_win_r2 += winners[idx + 1] == pw
        if winners[idx + 1] == pw:
            stats.pistol_win_r3_n += 1
            stats.pistol_win_r3 += winners[idx + 2] == pw
        # Rounds until the pistol loser's first full buy.
        loser = "B" if pw == "A" else "A"
        for j in range(idx + 1, min(idx + HALF_ROUNDS, len(logs))):
            lg = logs[j]
            a_side = lg.a_side
            side = a_side if loser == "A" else ("war" if a_side == "cov" else "cov")
            if lg.plans[side] == "full":
                stats.first_full.append(j - idx)
                break
    # Streak effect, gun rounds only (skip rounds 1-2 of each half and overtime).
    for i, lg in enumerate(logs):
        n = lg.number
        if n > 2 * HALF_ROUNDS or (n - 1) % HALF_ROUNDS < 2:
            continue
        half_start = ((n - 1) // HALF_ROUNDS) * HALF_ROUNDS
        prev = winners[half_start:i]
        if not prev:
            continue
        last = prev[-1]
        k = 0
        for w in reversed(prev):
            if w == last:
                k += 1
            else:
                break
        k = min(k, 5)
        stats.streak_win[k][1] += 1
        stats.streak_win[k][0] += winners[i] == last


def run_variant(variant: Variant, matches: int, seed: int) -> Stats:
    rng = SplitMix64(seed)
    st = Stats()
    for _ in range(matches):
        teams, logs = play_match(rng, variant)
        analyse(st, teams, logs)
        for lg in logs:
            st.player_rounds += 2 * TEAM_SIZE
            st.capped += lg.capped
    return st


def pct(n: int, d: int) -> str:
    return f"{100.0 * n / d:.1f}%" if d else "—"


def render_mc(matches: int, seed: int) -> str:
    results = [(v, run_variant(v, matches, seed)) for v in VARIANTS]
    out = []
    rows = []
    for v, st in results:
        ff = sorted(st.first_full)
        mean_ff = sum(ff) / len(ff) if ff else float("nan")
        rows.append([v.label, pct(st.pistol_win_r2, st.pistol_win_r2_n), pct(st.pistol_win_r3, st.pistol_win_r3_n),
                     f"{mean_ff:.2f}", pct(st.upsets[0], st.upsets[1]),
                     f"{st.rounds / st.matches:.1f}", pct(st.overtime, st.matches),
                     f"{sum(st.margins) / len(st.margins):.1f}", pct(st.capped, st.player_rounds)])
    out.append(table(["Loss-bonus rule", "Pistol winner also wins round 2", "…and round 3",
                      "Rounds until pistol loser's first full buy", "Underdog buy beats a full buy",
                      "Rounds per match", "Overtime", "Mean final margin", "Player-rounds at the gold cap"], rows,
                     ["l", "r", "r", "r", "r", "r", "r", "r", "r"]))
    out.append("")
    rows = []
    for v, st in results:
        cells = [v.key]
        for k in range(1, 6):
            w, n = st.streak_win[k]
            cells.append(pct(w, n))
        rows.append(cells)
    out.append("Probability that the team which won the last *k* rounds in a row also wins the next one "
               "(gun rounds only: rounds 1–2 of each half and overtime excluded; 50% = no snowball):")
    out.append("")
    out.append(table(["Rule", "k = 1", "k = 2", "k = 3", "k = 4", "k ≥ 5"], rows))
    out.append("")
    rows = []
    for v, st in results:
        tot = sum(st.plans.values())
        rows.append([v.key] + [pct(st.plans[p], tot) for p in ("pistol", "eco", "force", "full")])
    out.append("Buy mix (share of team-rounds):")
    out.append("")
    out.append(table(["Rule", "Pistol", "Eco", "Force", "Full"], rows))
    return "\n".join(out)


def render_ladder() -> str:
    """Deterministic ledgers: income of a team that keeps losing, and the gold a
    team keeps after breaking a losing streak with one win (no kills, no plants)."""
    rows = []
    bank_save = START_GOLD - 650          # pistol: Ward bought, then saves every round
    for n in range(1, 7):
        lvl = min(n - 1, len(LOSS_LADDER) - 1)
        inc = LOSS_LADDER[lvl]
        bank_save += inc
        rows.append([n, inc, inc + PLANT_LOSS_BONUS, bank_save])
    out = [table(["Consecutive losses", "Loss bonus", "Covenant, lost after planting",
                  "Bank if saving every round"], rows), ""]
    out.append("A team loses *n* rounds, wins one, then loses again. Loss bonus paid for that next loss:")
    out.append("")
    rows = []
    for n in range(1, 6):
        level = min(n, len(LOSS_LADDER) - 1)
        step = LOSS_LADDER[max(level - 1, 0)]
        reset = LOSS_LADDER[0]
        rows.append([n, step, reset, step - reset, (step - reset) * TEAM_SIZE])
    out.append(table(["Losses before the win", "Plan: step down one level", "Classic: reset to bottom",
                      "Difference per player", "Difference per team"], rows))
    return "\n".join(out)


def render_price_power() -> str:
    sys.path.insert(0, str(HERE))
    import ttk_calc  # noqa: E402  (same directory)
    arsenal = ttk_calc.load_arsenal(HERE / "arsenal.csv")
    rows = []
    for a in arsenal:
        if a.category not in ("wand", "primary") or a.attack in ("splash_only", "greater_splash"):
            continue
        un = ttk_calc.hits_to_kill(a, "chest", "none")
        wd = ttk_calc.hits_to_kill(a, "chest", "ward")
        payback = "never" if a.kill_reward == 0 else (
            "free" if a.cost == 0 else f"{math.ceil(a.cost / a.kill_reward)} kill"
            + ("s" if math.ceil(a.cost / a.kill_reward) > 1 else ""))
        rows.append([a.name, a.side, a.cost, a.kill_reward, payback, ttk_calc.fmt_kill(a, un), ttk_calc.fmt_kill(a, wd),
                     f"{a.move_speed:g}" if a.move_speed else "—"])
    rows.sort(key=lambda r: int(r[2]))
    return table(["Item", "Side", "Cost", "Kill reward", "Pays for itself after", "Chest, no ward", "Chest, ward",
                  "Speed"], rows, ["l", "l", "r", "r", "r", "r", "r", "r"])


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--matches", type=int, default=3000, help="Monte-Carlo matches per variant (default %(default)s)")
    ap.add_argument("--seed", type=int, default=20261214, help="RNG seed (default %(default)s)")
    ap.add_argument("--section", choices=["all", "worked", "mc", "ladder", "price"], default="all")
    args = ap.parse_args(argv)
    parts = []
    if args.section in ("all", "ladder"):
        parts += ["#### Loss-bonus ledger", "", render_ladder(), ""]
    if args.section in ("all", "price"):
        parts += ["#### Price versus power", "", render_price_power(), ""]
    if args.section in ("all", "worked"):
        parts += ["#### Worked example: a 24-round match (team A starts as the Covenant)", "", render_worked(), ""]
    if args.section in ("all", "mc"):
        parts += [f"#### Monte-Carlo comparison ({args.matches} matches per rule, seed {args.seed})", "",
                  render_mc(args.matches, args.seed), ""]
    sys.stdout.write("\n".join(parts) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
