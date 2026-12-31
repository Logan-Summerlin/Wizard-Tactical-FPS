// The Sunder rules module: match phases, rounds, economy and the hooks (see sv_sunder.h).
#include "game/server/sv_sunder.h"

#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "game/server/game_system.h"
#include "game/server/sv_sunder_internal.h"

namespace game {

namespace {

constexpr f32 kWarmupRespawnSeconds = 1.5f;
constexpr f32 kKillCreditSeconds = 5.0f;  // falls credit the last enemy within 5 s
constexpr f32 kAssistDamage = 40.0f;      // damage to a victim that counts as an assist
constexpr u32 kMaxScratchWorlds = 8;

// ---- Per-world scratch registry ----

struct Registry {
    const GameWorld* worlds[kMaxScratchWorlds] = {};
    SunderScratch* scratch[kMaxScratchWorlds] = {};
    SunderScratch fallback;
};

Registry& registry() {
    static Registry r;
    return r;
}

void hook_map_load(GameWorld& w, void*) {
    Registry& r = registry();
    for (u32 i = 0; i < kMaxScratchWorlds; ++i) {
        if (r.worlds[i] == &w) {
            *r.scratch[i] = SunderScratch{};
            return;
        }
    }
    for (u32 i = 0; i < kMaxScratchWorlds; ++i) {
        if (r.worlds[i]) continue;
        r.scratch[i] = grim::mem_new<SunderScratch>(grim::MemTag::Game);
        r.worlds[i] = &w;
        return;
    }
}

void hook_map_unload(GameWorld& w, void*) {
    Registry& r = registry();
    for (u32 i = 0; i < kMaxScratchWorlds; ++i) {
        if (r.worlds[i] != &w) continue;
        grim::mem_delete(r.scratch[i]);
        r.scratch[i] = nullptr;
        r.worlds[i] = nullptr;
    }
}

// ---- Small helpers ----

bool playing_team(u8 team) { return team == kTeamCovenant || team == kTeamWardens; }

SunderRules const& rules_of(const GameWorld& w) { return w.rules().sunder; }

u32 ticks_after(const GameWorld& w, f32 seconds) { return w.tick() + sunder_ticks(seconds); }

void set_phase(GameWorld& w, MatchPhase phase, f32 seconds) {
    SunderState& s = w.sunder();
    s.phase = phase;
    const u32 end = seconds > 0.0f ? ticks_after(w, seconds) : w.tick();
    s.phase_end_tick = end > 0 ? end : 1u;  // 0 means "no end"
}

// Gold every player gets at the start of a half (regulation or overtime).
u32 half_start_money(const GameWorld& w) {
    return w.sunder().overtime_index > 0 ? rules_of(w).overtime_start_money : rules_of(w).start_money;
}

// The first gold of a player who joins a team in a match: what the last one who left it had, or the start money.
void give_joining_gold(GameWorld& w, u32 slot) {
    SunderScratch& sc = sunder_scratch(w);
    if (sc.has_gold[slot]) return;
    sc.has_gold[slot] = true;
    PlayerComponent* p = w.player(slot);
    u32& left = sc.left_count[p->team];
    p->gold = left > 0 ? sc.left_gold[p->team][--left] : half_start_money(w);
}

// A player leaves their team: their gold stays with it.
void leave_gold(GameWorld& w, u32 slot) {
    SunderScratch& sc = sunder_scratch(w);
    const PlayerComponent* p = w.player(slot);
    u32& left = sc.left_count[p->team];
    if (sc.has_gold[slot] && playing_team(p->team) && left < kMaxPlayers) sc.left_gold[p->team][left++] = p->gold;
    sc.has_gold[slot] = false;
}

// The base kit of a side, plus what a survivor kept (scratch kit), for a spawning player.
void give_spawn_kit(GameWorld& w, u32 slot) {
    PlayerComponent* p = w.player(slot);
    SunderKit& kit = sunder_scratch(w).kits[slot];
    if (kit.valid) {
        for (u32 i = 0; i < kit.count; ++i) w.add_inventory_item(slot, kit.items[i]);
        p->ward = kit.ward;
        p->has_hood = kit.hood;
        if (kit.sigil) p->mode_flags |= kModeHasSigil;
        kit = SunderKit{};
    } else {
        u16 base[4];
        const u32 n = sunder_base_loadout(w.items(), p->team, base, 4);
        for (u32 i = 0; i < n; ++i) w.add_inventory_item(slot, base[i]);
    }
    // Hold the best item (the primary, else the wand).
    p->held_index = p->inventory_count > 0 ? u8{0} : kNoHeldItem;
    p->last_held_index = p->inventory_count > 1 ? u8{1} : kNoHeldItem;
}

void reset_player_round(PlayerComponent& p) {
    for (f32& d : p.round_damage_from) d = 0.0f;
    p.last_enemy_attacker = kNullEntity;
    p.last_enemy_damage_tick = 0;
    p.last_enemy_item = 0;
    p.round_kills = 0;
    p.mode_flags = static_cast<u16>(p.mode_flags & (kModeHasSigil | kModeReady));
}

// Clears every dropped item, the planted Rift, projectiles and thrown items in flight, the
// fields on the ground, minions and Barriers (a new round starts clean).
void clear_round_entities(GameWorld& w) {
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        const EntityCore& e = w.entities().at(i);
        if (e.type == EntityType::DroppedItem || e.type == EntityType::RiftSeed || e.type == EntityType::Projectile ||
            e.type == EntityType::AreaField || e.type == EntityType::Minion || e.type == EntityType::Barrier) {
            w.free_entity(w.entities().handle_of(i));
        }
    }
    w.sunder().seed = kNullEntity;
}

// Timed portcullises (func_portcullis without "starts open"): every round starts with them closing, and they open
// open_delay seconds after the freeze time ends.
template <typename Fn>
void for_each_timed_gate(GameWorld& w, Fn fn) {
    const u32 hw = w.entities().high_water();
    for (u32 i = 0; i < hw; ++i) {
        MoverComponent* m = w.movers().get(i);
        if (m && m->kind == MoverKind::Portcullis && !(m->spawnflags & 1u)) fn(w.entities().handle_of(i), *m);
    }
}

void close_gates(GameWorld& w) {
    for_each_timed_gate(w, [&w](EntityHandle h, MoverComponent& m) {
        m.open_tick = 0;
        w.mover_close(h, kNullEntity);
    });
}

void time_gates(GameWorld& w) {
    for_each_timed_gate(w, [&w](EntityHandle, MoverComponent& m) {
        m.open_tick = w.tick() + seconds_to_ticks(m.open_delay);
        if (m.open_tick == 0) m.open_tick = 1;
    });
}

// ---- Phases ----

void start_round(GameWorld& w);
void reset_economy(GameWorld& w);

void enter_warmup(GameWorld& w) {
    SunderState& s = w.sunder();
    s = SunderState{};
    if (rules_of(w).warmup_time <= 0.0f) {
        set_phase(w, MatchPhase::Countdown, rules_of(w).countdown_time);
        return;
    }
    set_phase(w, MatchPhase::Warmup, rules_of(w).warmup_time);
    SunderScratch& sc = sunder_scratch(w);
    sc.round_respawn = true;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        if (!p) continue;
        p->gold = rules_of(w).warmup_money;
        if (playing_team(p->team)) w.respawn_player(slot);
    }
    sc.round_respawn = false;
}

void start_match(GameWorld& w) {
    SunderState& s = w.sunder();
    s = SunderState{};
    s.match_started = 1;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        if (!p) continue;
        p->kills = 0;
        p->deaths = 0;
        p->assists = 0;
        p->mvps = 0;
        p->mode_flags = 0;
    }
    reset_economy(w);
    sunder_event(w, ModeEventKind::MatchStart, kNullEntity);
    start_round(w);
}

// Remembers what every living player carries (survivors keep their kit).
void stash_survivors(GameWorld& w) {
    SunderScratch& sc = sunder_scratch(w);
    const u16 seed = sunder_seed_item(w);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        SunderKit& kit = sc.kits[slot];
        kit = SunderKit{};
        if (!p || !p->alive || !playing_team(p->team)) continue;
        kit.valid = true;
        for (u32 i = 0; i < p->inventory_count; ++i) {
            if (seed && p->inventory[i] == seed - 1u) continue;  // the seed is assigned anew each round
            kit.items[kit.count++] = p->inventory[i];
        }
        kit.ward = p->ward;
        kit.hood = p->has_hood;
        kit.sigil = (p->mode_flags & kModeHasSigil) != 0;
    }
}

void start_round(GameWorld& w) {
    SunderState& s = w.sunder();
    SunderScratch& sc = sunder_scratch(w);
    stash_survivors(w);
    clear_round_entities(w);
    w.restore_breakables();
    close_gates(w);
    ++s.round_number;
    s.result = RoundEndReason::None;
    s.winner = kTeamNone;
    s.planter = 0;
    s.sealer = 0;
    s.round_planter = 0;
    s.rift_site = 0;
    s.seal_progress = 0;
    s.seal_progress_base = 0;
    s.seal_rate = 0;
    s.live_end_tick = 0;
    s.rift_end_tick = 0;
    s.result_tick = 0;
    s.seed_safe_valid = 0;
    set_phase(w, MatchPhase::FreezeTime, rules_of(w).freeze_time);
    s.buy_end_tick = s.phase_end_tick + sunder_ticks(rules_of(w).buy_time);
    for (u32 i = 0; i < kMaxPurchases * kMaxPlayers; ++i) sc.purchases[i / kMaxPurchases][i % kMaxPurchases] = {};
    for (u32& n : sc.purchase_count) n = 0;
    sc.round_respawn = true;
    // Everyone leaves the map first, so nobody's old position blocks a spawn point of their side.
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        if (!p) continue;
        reset_player_round(*p);
        w.despawn_player(slot);
    }
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (p && playing_team(p->team)) w.respawn_player(slot);
    }
    sc.round_respawn = false;
    sunder_assign_seed(w);
    if (GameEvent* ev = sunder_event(w, ModeEventKind::RoundStart, kNullEntity)) ev->iparam = s.round_number;
}

void go_live(GameWorld& w) {
    SunderState& s = w.sunder();
    set_phase(w, MatchPhase::Live, 0.0f);
    s.phase_end_tick = 0;
    s.live_end_tick = ticks_after(w, rules_of(w).round_time);
    s.buy_end_tick = ticks_after(w, rules_of(w).buy_time);
    time_gates(w);
    sunder_event(w, ModeEventKind::RoundLive, kNullEntity);
}

// A new match, halftime and overtime halves: the economy and the kits start over.
void reset_economy(GameWorld& w) {
    SunderState& s = w.sunder();
    SunderScratch& sc = sunder_scratch(w);
    for (u8& l : s.loss_level) l = static_cast<u8>(rules_of(w).starting_loss_level);
    for (u32& left : sc.left_count) left = 0;
    const u32 money = half_start_money(w);
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        sc.has_gold[slot] = p != nullptr;
        if (!p) continue;
        p->gold = money;
        w.clear_inventory(slot);
        sc.kits[slot] = SunderKit{};
        if (p->alive) w.despawn_player(slot);  // nobody carries a kit into the new half
    }
}

void swap_sides(GameWorld& w) {
    SunderState& s = w.sunder();
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (p && playing_team(p->team)) w.set_player_team(slot, team_opponent(p->team));
    }
    const u8 score = s.score[kTeamCovenant];
    s.score[kTeamCovenant] = s.score[kTeamWardens];
    s.score[kTeamWardens] = score;
    const u8 base = s.overtime_base[kTeamCovenant];
    s.overtime_base[kTeamCovenant] = s.overtime_base[kTeamWardens];
    s.overtime_base[kTeamWardens] = base;
}

void after_round_end(GameWorld& w) {
    SunderState& s = w.sunder();
    u8 winner = kTeamNone;
    switch (sunder_after_round(rules_of(w), s, &winner)) {
        case MatchFlow::NextRound: start_round(w); return;
        case MatchFlow::Halftime:
            set_phase(w, MatchPhase::Halftime, rules_of(w).halftime_duration);
            sunder_event(w, ModeEventKind::Halftime, kNullEntity);
            return;
        case MatchFlow::OvertimeStart:
            set_phase(w, MatchPhase::OvertimeIntro, rules_of(w).overtime_intro);
            if (GameEvent* ev = sunder_event(w, ModeEventKind::OvertimeStart, kNullEntity)) {
                ev->iparam = s.overtime_index + 1;
            }
            return;
        case MatchFlow::MatchEnd:
            set_phase(w, MatchPhase::MatchEnd, rules_of(w).match_end_duration);
            s.winner = winner;
            if (GameEvent* ev = sunder_event(w, ModeEventKind::MatchEnd, kNullEntity)) ev->id = winner;
            game_log(w, grim::LogLevel::Info, "sunder: match over after %u rounds: Covenant %u - Wardens %u",
                     s.round_number, s.score[kTeamCovenant], s.score[kTeamWardens]);
            return;
    }
}

bool all_humans_ready(const GameWorld& w) {
    u32 humans = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || p->bot || !playing_team(p->team)) continue;
        ++humans;
        if (!(p->mode_flags & kModeReady)) return false;
    }
    return humans > 0;
}

// Step 0: phase timers (and the start of a fresh match).
void run_phase_timers(GameWorld& w) {
    SunderState& s = w.sunder();
    const u32 tick = w.tick();
    if (s.phase == MatchPhase::Warmup && s.phase_end_tick == 0 && s.match_started == 0 && s.round_number == 0) {
        enter_warmup(w);  // a new Sunder world (or the mode just switched on)
        return;
    }
    const bool due = s.phase_end_tick != 0 && tick >= s.phase_end_tick;
    switch (s.phase) {
        case MatchPhase::Warmup:
            if (due || all_humans_ready(w)) set_phase(w, MatchPhase::Countdown, rules_of(w).countdown_time);
            break;
        case MatchPhase::Countdown:
            if (due) start_match(w);
            break;
        case MatchPhase::FreezeTime:
            if (due) go_live(w);
            break;
        case MatchPhase::RoundEnd:
            if (due) after_round_end(w);
            break;
        case MatchPhase::Halftime:
            if (due) {
                swap_sides(w);
                reset_economy(w);
                start_round(w);
            }
            break;
        case MatchPhase::OvertimeIntro:
            if (due) {
                ++s.overtime_index;
                for (u32 t = 0; t < kTeamCount; ++t) s.overtime_base[t] = s.score[t];
                reset_economy(w);
                start_round(w);
            }
            break;
        case MatchPhase::MatchEnd:
            if (due) enter_warmup(w);
            break;
        default: break;
    }
}

// The restrictions of the phase for every player this tick (kModeFrozen, kModeNoCast, kModeCanBuy).
void apply_player_flags(GameWorld& w) {
    const MatchPhase phase = w.sunder().phase;
    const bool frozen =
        phase == MatchPhase::FreezeTime || phase == MatchPhase::Halftime || phase == MatchPhase::OvertimeIntro;
    const bool no_cast = frozen || phase == MatchPhase::Countdown || phase == MatchPhase::MatchEnd;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        PlayerComponent* p = w.player(slot);
        if (!p) continue;
        u16 f = static_cast<u16>(p->mode_flags & ~(kModeFrozen | kModeNoCast | kModeCanBuy));
        if (frozen) f |= kModeFrozen;
        if (no_cast) f |= kModeNoCast;
        p->mode_flags = f;
        if (sunder_can_buy(w, slot, nullptr)) p->mode_flags |= kModeCanBuy;
    }
}

// ---- End of the tick: steps 4-8 ----

// Living players per side. A side with nobody on it counts as alive: a lone player (or one team of
// bots) plays rounds out on the clock instead of winning each one by elimination at once.
void team_alive(const GameWorld& w, bool* covenant, bool* wardens) {
    bool present[kTeamCount] = {};
    bool alive[kTeamCount] = {};
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || !playing_team(p->team)) continue;
        present[p->team] = true;
        if (p->alive) alive[p->team] = true;
    }
    *covenant = alive[kTeamCovenant] || !present[kTeamCovenant];
    *wardens = alive[kTeamWardens] || !present[kTeamWardens];
}

void run_round_rules(GameWorld& w) {
    SunderState& s = w.sunder();
    if (s.phase != MatchPhase::Live && s.phase != MatchPhase::RiftPlanted) return;
    // Steps 4-5: channels and objectives (a plant changes the phase to RiftPlanted).
    const bool sealed = sunder_run_channels(w);
    // Steps 6-7: eliminations, then timers.
    RoundEvalInput in;
    in.phase = s.phase;
    in.tick = w.tick();
    in.live_end_tick = s.live_end_tick;
    in.rift_end_tick = s.rift_end_tick;
    in.seal_completed = sealed;
    team_alive(w, &in.covenant_alive, &in.wardens_alive);
    const RoundEvalResult r = sunder_evaluate_round(in);
    // Step 8: the round end.
    if (r.reason != RoundEndReason::None) sunder_end_round(w, r.reason, r.winner);
}

// The scoreboard part of the player config strings ("\kills\deaths\assists\mvps\alive") and the gold, which only
// the own team may read.
void write_player_strings(GameWorld& w) {
    // Ten formatted strings per tick for numbers that change a few times per round: only when one of them changed, or
    // any config string did (set_player_info clears the scores of a player who joins or changes sides).
    grim::Hasher64 key;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p) continue;
        const u32 numbers[] = {slot, p->team, p->kills, p->deaths, p->assists, p->mvps, p->alive ? 1u : 0u, p->gold};
        key.update(numbers, sizeof(numbers));
    }
    SunderScratch& sc = sunder_scratch(w);
    if (key.digest() == sc.scores_key && w.config_strings().serial() == sc.scores_serial) return;
    grim::FixedString<kConfigStringLength> gold[kTeamCount];
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p) continue;
        char extra[64];
        grim::str_format(extra, sizeof(extra), "\\%u\\%u\\%u\\%u\\%d", p->kills, p->deaths, p->assists, p->mvps,
                         p->alive ? 1 : 0);
        w.set_player_info(slot, extra);
        if (playing_team(p->team)) sunder_gold_append(gold[p->team], slot, p->gold);
    }
    for (u32 team = 0; team < kTeamCount; ++team) w.config_strings().set(team_gold_string(team), gold[team].view());
    sc.scores_key = key.digest();
    sc.scores_serial = w.config_strings().serial();
}

void write_hud_string(GameWorld& w) {
    char text[kConfigStringLength];
    const SunderState& s = w.sunder();
    if (sunder_hud_encode(s, rules_of(w), s.phase == MatchPhase::MatchEnd ? s.winner : static_cast<u8>(kTeamNone), text,
                          sizeof(text))) {
        w.config_strings().set(kCsModeState, text);
    }
}

// The round MVP: most kills this round on the winning team (the planter or sealer breaks ties).
void award_mvp(GameWorld& w, u8 winner) {
    i32 best = -1;
    u32 best_kills = 0;
    const SunderState& s = w.sunder();
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || p->team != winner) continue;
        const bool objective =
            s.round_planter == slot + 1 || (s.result == RoundEndReason::Seal && s.sealer == slot + 1);
        const u32 score = static_cast<u32>(p->round_kills) * 2u + (objective ? 1u : 0u);
        if (best < 0 || score > best_kills) {
            best = static_cast<i32>(slot);
            best_kills = score;
        }
    }
    if (best >= 0) ++w.player(static_cast<u32>(best))->mvps;
}

// ---- Hooks ----

void hook_tick_begin(GameWorld& w, void*) {
    if (!game_rules_sunder(w.rules())) return;
    run_phase_timers(w);
    apply_player_flags(w);
}

void hook_player_spawn(GameWorld& w, EntityHandle h, void*) {
    if (!game_rules_sunder(w.rules())) return;
    const i32 slot = w.player_slot(h);
    if (slot < 0) return;
    PlayerComponent* p = w.player(static_cast<u32>(slot));
    const SunderState& s = w.sunder();
    const bool in_round = sunder_scratch(w).round_respawn;
    // Warmup: everyone plays (16,000 gold per spawn). A player who joins during the freeze time plays too;
    // later in a round, or without a side, they wait for the next round.
    if (!playing_team(p->team) || (!in_round && s.phase != MatchPhase::Warmup && s.phase != MatchPhase::FreezeTime)) {
        w.despawn_player(static_cast<u32>(slot));
        if (playing_team(p->team)) give_joining_gold(w, static_cast<u32>(slot));
        return;
    }
    if (s.phase == MatchPhase::Warmup) p->gold = rules_of(w).warmup_money;
    if (s.phase == MatchPhase::FreezeTime) give_joining_gold(w, static_cast<u32>(slot));
    give_spawn_kit(w, static_cast<u32>(slot));
}

void hook_player_cmd(GameWorld& w, EntityHandle h, const UserCmd& cmd, void*) {
    if (!game_rules_sunder(w.rules())) return;
    const i32 slot = w.player_slot(h);
    if (slot >= 0) sunder_channel_cmd(w, static_cast<u32>(slot), cmd);
}

void hook_damage(GameWorld& w, EntityHandle target, const DamageInfo& info, const DamageResult& r, void*) {
    if (!game_rules_sunder(w.rules())) return;
    const i32 victim = w.player_slot(target);
    const i32 attacker = w.player_slot(info.attacker);
    if (victim < 0 || attacker < 0 || victim == attacker) return;
    PlayerComponent* v = w.player(static_cast<u32>(victim));
    const PlayerComponent* a = w.player(static_cast<u32>(attacker));
    if (!v || !a || a->team == v->team) return;  // team damage never interrupts or credits
    v->round_damage_from[attacker] += r.to_health + r.to_ward;
    v->last_enemy_attacker = info.attacker;
    v->last_enemy_damage_tick = w.tick();
    v->last_enemy_item = info.item;
    const SunderState& s = w.sunder();
    const bool channelling = s.planter == static_cast<u32>(victim) + 1 || s.sealer == static_cast<u32>(victim) + 1;
    if (channelling && rules_of(w).channel_interrupt_on_damage) sunder_cancel_channel_of(w, static_cast<u32>(victim));
}

u32 kill_reward(const GameWorld& w, u16 item_plus_one) {
    if (item_plus_one == 0 || item_plus_one > w.items().count()) return rules_of(w).kill_reward_default;
    const u32 r = w.items().at(item_plus_one - 1u).kill_reward;
    return r ? r : rules_of(w).kill_reward_default;
}

void credit_assists(GameWorld& w, const PlayerComponent& victim, i32 killer) {
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        if (static_cast<i32>(s) == killer || victim.round_damage_from[s] < kAssistDamage) continue;
        if (PlayerComponent* a = w.player(s); a && a->team != victim.team) ++a->assists;
    }
}

// Kill rewards and statistics.
void reward_kill(GameWorld& w, u32 victim_slot, const DamageInfo& info) {
    PlayerComponent* v = w.player(victim_slot);
    i32 killer = w.player_slot(info.attacker);
    u16 item = info.item;
    if (killer == static_cast<i32>(victim_slot) || killer < 0) {
        // Self-inflicted or world death: the last enemy who hurt the victim within 5 s gets the kill.
        killer = -1;
        if (v->last_enemy_attacker.valid() &&
            w.tick() - v->last_enemy_damage_tick <= sunder_ticks(kKillCreditSeconds)) {
            killer = w.player_slot(v->last_enemy_attacker);
            item = v->last_enemy_item;
            if (killer >= 0) ++w.player(static_cast<u32>(killer))->kills;
        }
    }
    if (killer < 0) return;
    PlayerComponent* k = w.player(static_cast<u32>(killer));
    if (k->team == v->team) {
        // A team kill: no reward, a penalty, and -1 on the scoreboard (the world counted +1).
        k->kills = k->kills >= 2 ? static_cast<u16>(k->kills - 2) : u16{0};
        sunder_give_gold(w, static_cast<u32>(killer), -static_cast<i32>(rules_of(w).teamkill_penalty),
                         RewardReason::TeamKill);
        return;
    }
    ++k->round_kills;
    sunder_give_gold(w, static_cast<u32>(killer), static_cast<i32>(kill_reward(w, item)), RewardReason::Kill);
    credit_assists(w, *v, killer);
}

// Destroying an enemy minion pays its kill reward.
void reward_minion_kill(GameWorld& w, EntityHandle victim, const DamageInfo& info) {
    const MinionComponent* m = w.minions().get(victim.index());
    const EntityCore* e = w.entity(victim);
    const i32 killer = w.player_slot(info.attacker);
    if (!m || !e || killer < 0 || w.player(static_cast<u32>(killer))->team == e->team) return;
    sunder_give_gold(w, static_cast<u32>(killer), static_cast<i32>(m->kill_reward), RewardReason::Kill);
}

void hook_player_death(GameWorld& w, EntityHandle victim, const DamageInfo& info, void*) {
    if (!game_rules_sunder(w.rules())) return;
    const i32 slot = w.player_slot(victim);
    if (slot < 0) {
        if (w.minions().has(victim.index()) && !sunder_scratch(w).erupting) reward_minion_kill(w, victim, info);
        return;
    }
    PlayerComponent* p = w.player(static_cast<u32>(slot));
    const SunderState& s = w.sunder();
    sunder_cancel_channel_of(w, static_cast<u32>(slot));
    if (s.phase == MatchPhase::Warmup) {
        p->respawn_tick = ticks_after(w, kWarmupRespawnSeconds);
        return;
    }
    p->respawn_tick = 0;
    if (!sunder_scratch(w).erupting) reward_kill(w, static_cast<u32>(slot), info);
    sunder_drop_carried(w, static_cast<u32>(slot));
    // The dead lose everything else: utility, ward, the Sigil.
    w.clear_inventory(static_cast<u32>(slot));
}

void hook_tick_end(GameWorld& w, void*) {
    if (!game_rules_sunder(w.rules())) return;
    run_round_rules(w);
    sunder_run_seed(w);
    sunder_run_spotting(w);
    write_hud_string(w);
    write_player_strings(w);
}

void hook_player_action(GameWorld& w, EntityHandle h, PlayerAction action, u16 arg, void*) {
    if (!game_rules_sunder(w.rules())) return;
    const i32 slot = w.player_slot(h);
    if (slot < 0) return;
    PlayerComponent* p = w.player(static_cast<u32>(slot));
    switch (action) {
        case PlayerAction::Buy: sunder_buy(w, static_cast<u32>(slot), arg); break;
        case PlayerAction::Sell: sunder_sell(w, static_cast<u32>(slot), arg); break;
        case PlayerAction::JoinTeam:
            if ((w.sunder().phase == MatchPhase::Warmup || (!p->alive && !p->deaths && !p->death_tick)) &&
                (arg == kTeamCovenant || arg == kTeamWardens)) {
                leave_gold(w, static_cast<u32>(slot));
                w.set_player_team(static_cast<u32>(slot), static_cast<u8>(arg));
                p->mode_flags = 0;
                w.respawn_player(static_cast<u32>(slot));
            }
            break;
        case PlayerAction::Ready: p->mode_flags |= kModeReady; break;
        case PlayerAction::Unready: p->mode_flags = static_cast<u16>(p->mode_flags & ~kModeReady); break;
        default: break;
    }
}

void hook_entity_free(GameWorld& w, EntityHandle h, void*) {
    if (!game_rules_sunder(w.rules())) return;
    const i32 player = w.player_slot(h);
    if (player < 0) return;
    const u32 slot = static_cast<u32>(player);
    // A player leaving: the channel stops, what can be sold back is, the rest of what they carry drops.
    sunder_cancel_channel_of(w, slot);
    SunderScratch& sc = sunder_scratch(w);
    if (w.sunder().phase == MatchPhase::FreezeTime) {
        for (u32 i = sc.purchase_count[slot]; i-- > 0;) {
            if (i < sc.purchase_count[slot]) sunder_sell(w, slot, sc.purchases[slot][i].item);
        }
    }
    sc.purchase_count[slot] = 0;
    leave_gold(w, slot);
    if (w.player(slot)->alive) sunder_drop_carried(w, slot);
}

}  // namespace

// ---- Shared with the module's other files ----

SunderScratch& sunder_scratch(const GameWorld& w) {
    Registry& r = registry();
    for (u32 i = 0; i < kMaxScratchWorlds; ++i) {
        if (r.worlds[i] == &w) return *r.scratch[i];
    }
    return r.fallback;
}

bool sunder_is_buy_phase(const GameWorld& w) {
    const SunderState& s = w.sunder();
    if (s.phase == MatchPhase::Warmup || s.phase == MatchPhase::FreezeTime) return true;
    return s.phase == MatchPhase::Live && w.tick() < s.buy_end_tick;
}

GameEvent* sunder_event(GameWorld& w, ModeEventKind kind, EntityHandle entity) {
    GameEvent* ev = w.push_event(GameEventType::Mode, entity);
    if (ev) ev->flags = static_cast<u8>(kind);
    return ev;
}

void sunder_give_gold(GameWorld& w, u32 slot, i32 delta, RewardReason reason) {
    PlayerComponent* p = w.player(slot);
    if (!p || delta == 0) return;
    p->gold = sunder_add_gold(p->gold, delta, rules_of(w).max_money);
    if (GameEvent* ev = sunder_event(w, ModeEventKind::Reward, w.player_handle(slot))) {
        ev->iparam = delta;
        ev->id2 = static_cast<u16>(reason);
    }
}

u16 sunder_seed_item(const GameWorld& w) {
    const i32 id = w.items().find_id("rift_seed");
    return id >= 0 ? static_cast<u16>(id + 1) : u16{0};
}

void sunder_end_round(GameWorld& w, RoundEndReason reason, u8 winner) {
    SunderState& s = w.sunder();
    const SunderRules& r = rules_of(w);
    s.result = reason;
    s.winner = winner;
    s.result_tick = w.tick();
    award_mvp(w, winner);                              // before the channels stop: the planter and the sealer count
    if (reason == RoundEndReason::Seal) s.sealer = 0;  // completed, not cancelled
    sunder_cancel_channels(w);
    if (winner < kTeamCount && s.score[winner] < 255) ++s.score[winner];
    // Round income, then the loss levels move.
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        const PlayerComponent* p = w.player(slot);
        if (!p || !playing_team(p->team)) continue;
        const bool won = p->team == winner;
        const bool planted_lost = !won && p->team == kTeamCovenant && s.round_planter != 0;
        const u32 income = sunder_round_income(r, won, reason, s.loss_level[p->team], planted_lost);
        sunder_give_gold(w, slot, static_cast<i32>(income), won ? RewardReason::RoundWin : RewardReason::RoundLoss);
    }
    for (u8 t = kTeamCovenant; t <= kTeamWardens; ++t)
        s.loss_level[t] = sunder_loss_level_after(s.loss_level[t], t == winner);
    if (GameEvent* ev = sunder_event(w, ModeEventKind::RoundEnd, kNullEntity)) {
        ev->id = winner;
        ev->iparam = static_cast<i32>(reason);
    }
    game_log(w, grim::LogLevel::Info, "sunder: round %u to the %s (%s): Covenant %u - Wardens %u", s.round_number,
             team_name(winner), round_end_reason_name(reason), s.score[kTeamCovenant], s.score[kTeamWardens]);
    set_phase(w, MatchPhase::RoundEnd, r.round_end_delay);
    if (reason == RoundEndReason::Eruption) sunder_erupt(w);
}

u32 sunder_base_loadout(const ItemTable& items, u8 team, u16* out, u32 capacity) {
    const char* wand = team == kTeamWardens ? "warden_wand" : "hex_wand";
    u32 n = 0;
    for (const char* name : {wand, "dagger"}) {
        const i32 id = items.find_id(name);
        if (id >= 0 && n < capacity) out[n++] = static_cast<u16>(id);
    }
    return n;
}

void sv_sunder_init() {
    GameSystem s;
    s.name = "sunder";
    s.order = 50;  // before the spells (100): the kit exists when the spell system fills its charges
    s.on_map_load = hook_map_load;
    s.on_map_unload = hook_map_unload;
    s.on_tick_begin = hook_tick_begin;
    s.on_player_spawn = hook_player_spawn;
    s.on_player_cmd = hook_player_cmd;
    s.on_player_death = hook_player_death;
    s.on_damage = hook_damage;
    s.on_entity_free = hook_entity_free;
    s.on_player_action = hook_player_action;
    register_game_system(s);

    // The round rules judge a finished tick: every projectile, field and minion has done its damage.
    GameSystem rules;
    rules.name = "sunder_rules";
    rules.order = 900;
    rules.on_tick_end = hook_tick_end;
    register_game_system(rules);
}

void sv_sunder_shutdown() {
    unregister_game_system("sunder");
    unregister_game_system("sunder_rules");
    Registry& r = registry();
    for (u32 i = 0; i < kMaxScratchWorlds; ++i) {
        if (r.scratch[i]) grim::mem_delete(r.scratch[i]);
        r.scratch[i] = nullptr;
        r.worlds[i] = nullptr;
    }
}

}  // namespace game
