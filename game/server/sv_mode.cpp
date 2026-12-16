// The server host's game-mode settings (docs/design/sunder.md 2): the mode
// cvar, the Sunder rules built from defs/modes.gdf and defs/economy.gdf with
// the mp_* cvars on top, the buy menu, and the team a joining player gets.
//
// The world never reads cvars: sv_rules_from_cvars() copies these values into
// GameRules (recorded by demos). A cvar left at its default takes the GDF
// value; a cvar set by the user overrides it (modes.gdf header comment).
#include "engine/core/cvar.h"
#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "game/server/sv_main.h"

namespace game {

namespace {

grim::Cvar mp_mode("mp_mode", "sandbox", grim::CVAR_SERVER,
                   "Game mode for the next map or map_restart: sandbox or sunder");
grim::Cvar mp_humanteam("mp_humanteam", "auto", grim::CVAR_SERVER | grim::CVAR_ARCHIVE,
                        "Sunder: the side human players join: auto, covenant or wardens");

// Sunder cvars (sunder-rules.md 12, PROJECT_PLAN appendix A). Defaults equal the design documents.
grim::Cvar mp_warmup_time("mp_warmup_time", "0", grim::CVAR_SERVER, "Warmup seconds (0 = none)", 0.0f, 3600.0f);
grim::Cvar mp_match_countdown("mp_match_countdown", "10", grim::CVAR_SERVER, "Countdown before round 1 (s)", 0.0f,
                              600.0f);
grim::Cvar mp_freezetime("mp_freezetime", "15", grim::CVAR_SERVER, "Freeze and buy time at round start (s)", 0.0f,
                         600.0f);
grim::Cvar mp_buytime("mp_buytime", "20", grim::CVAR_SERVER, "Buying after the freeze time ends (s)", 0.0f, 600.0f);
grim::Cvar mp_roundtime("mp_roundtime", "115", grim::CVAR_SERVER, "Round time (s)", 5.0f, 3600.0f);
grim::Cvar mp_plant_time("mp_plant_time", "3.2", grim::CVAR_SERVER, "Plant channel (s)", 0.1f, 60.0f);
grim::Cvar mp_rift_timer("mp_rift_timer", "40", grim::CVAR_SERVER, "Seconds from the plant to the eruption", 1.0f,
                         600.0f);
grim::Cvar mp_seal_time("mp_seal_time", "10", grim::CVAR_SERVER, "Seal channel (s)", 0.1f, 120.0f);
grim::Cvar mp_seal_time_sigil("mp_seal_time_sigil", "5", grim::CVAR_SERVER, "Seal channel with a Sealing Sigil (s)",
                              0.1f, 120.0f);
grim::Cvar mp_seal_checkpoint("mp_seal_checkpoint", "0.5", grim::CVAR_SERVER,
                              "Seal progress kept after an interruption (fraction)", 0.0f, 1.0f);
grim::Cvar mp_channel_interrupt_on_damage("mp_channel_interrupt_on_damage", "1", grim::CVAR_SERVER,
                                          "Enemy damage cancels plant and Seal channels (D-15)", 0.0f, 1.0f);
grim::Cvar mp_round_restart_delay("mp_round_restart_delay", "7", grim::CVAR_SERVER, "Round-end delay (s)", 0.0f,
                                  120.0f);
grim::Cvar mp_halftime_duration("mp_halftime_duration", "20", grim::CVAR_SERVER, "Halftime (s)", 0.0f, 600.0f);
grim::Cvar mp_maxrounds("mp_maxrounds", "24", grim::CVAR_SERVER,
                        "Regulation rounds: 24 = MR12 (first to 13), 16 = MR8 (first to 9)", 2.0f, 98.0f);
grim::Cvar mp_overtime_enable("mp_overtime_enable", "1", grim::CVAR_SERVER, "Overtime at a regulation tie", 0.0f, 1.0f);
grim::Cvar mp_overtime_maxrounds("mp_overtime_maxrounds", "6", grim::CVAR_SERVER, "Rounds of one overtime (MR3)", 2.0f,
                                 30.0f);
grim::Cvar mp_overtime_startmoney("mp_overtime_startmoney", "10000", grim::CVAR_SERVER,
                                  "Gold at the start of each overtime half", 0.0f, 65535.0f);
grim::Cvar mp_match_can_clinch("mp_match_can_clinch", "1", grim::CVAR_SERVER,
                               "End the match when a team reaches its target", 0.0f, 1.0f);
grim::Cvar mp_rift_radius("mp_rift_radius", "1500", grim::CVAR_SERVER, "Eruption blast radius (u)", 0.0f, 16384.0f);
grim::Cvar mp_rift_timer_hud("mp_rift_timer_hud", "0", grim::CVAR_SERVER, "Show the numeric Rift countdown", 0.0f,
                             1.0f);
grim::Cvar mp_seed_pickup_delay("mp_seed_pickup_delay", "1", grim::CVAR_SERVER,
                                "Re-pickup lock after dropping the Rift Seed (s)", 0.0f, 10.0f);
grim::Cvar mp_startmoney("mp_startmoney", "800", grim::CVAR_SERVER, "Gold at the start of each half", 0.0f, 65535.0f);
grim::Cvar mp_maxmoney("mp_maxmoney", "16000", grim::CVAR_SERVER, "Gold cap", 0.0f, 65535.0f);
grim::Cvar mp_starting_loss_level("mp_starting_loss_level", "0", grim::CVAR_SERVER,
                                  "Loss level at the start of each half (economy.md 7)", 0.0f, 4.0f);
grim::Cvar mp_buy_refund("mp_buy_refund", "1", grim::CVAR_SERVER, "Sell-back during the freeze time", 0.0f, 1.0f);
// Archetypes (docs/design/archetypes.md): off unless asked for, so scripted runs and tests play the
// Classic rule set; server.cfg and the main menu's Play Offline turn them on.
grim::Cvar mp_archetypes("mp_archetypes", "0", grim::CVAR_SERVER,
                         "Archetypes: passives and signature spells (0 = the Classic rule set)", 0.0f, 1.0f);
grim::Cvar mp_archetype_limit("mp_archetype_limit", "2", grim::CVAR_SERVER,
                              "Players of one team that may share an archetype", 1.0f, 5.0f);
grim::Cvar mp_tkpenalty_gold("mp_tkpenalty_gold", "300", grim::CVAR_SERVER, "Gold a team kill costs", 0.0f, 65535.0f);

// A cvar with the SunderRules field it sets and the GDF key that gives its default.
struct RuleCvar {
    grim::Cvar* cvar;
    f32 SunderRules::*f = nullptr;
    u32 SunderRules::*u = nullptr;
};

const RuleCvar kRuleCvars[] = {
    {&mp_warmup_time, &SunderRules::warmup_time},
    {&mp_match_countdown, &SunderRules::countdown_time},
    {&mp_freezetime, &SunderRules::freeze_time},
    {&mp_buytime, &SunderRules::buy_time},
    {&mp_roundtime, &SunderRules::round_time},
    {&mp_plant_time, &SunderRules::plant_time},
    {&mp_rift_timer, &SunderRules::rift_timer},
    {&mp_seal_time, &SunderRules::seal_time},
    {&mp_seal_time_sigil, &SunderRules::seal_time_sigil},
    {&mp_seal_checkpoint, &SunderRules::seal_checkpoint},
    {&mp_round_restart_delay, &SunderRules::round_end_delay},
    {&mp_halftime_duration, &SunderRules::halftime_duration},
    {&mp_rift_radius, &SunderRules::rift_radius},
    {&mp_seed_pickup_delay, &SunderRules::seed_pickup_delay},
    {&mp_channel_interrupt_on_damage, nullptr, &SunderRules::channel_interrupt_on_damage},
    {&mp_maxrounds, nullptr, &SunderRules::max_rounds},
    {&mp_overtime_enable, nullptr, &SunderRules::overtime_enable},
    {&mp_overtime_maxrounds, nullptr, &SunderRules::overtime_max_rounds},
    {&mp_overtime_startmoney, nullptr, &SunderRules::overtime_start_money},
    {&mp_match_can_clinch, nullptr, &SunderRules::match_can_clinch},
    {&mp_rift_timer_hud, nullptr, &SunderRules::rift_timer_hud},
    {&mp_startmoney, nullptr, &SunderRules::start_money},
    {&mp_maxmoney, nullptr, &SunderRules::max_money},
    {&mp_starting_loss_level, nullptr, &SunderRules::starting_loss_level},
    {&mp_buy_refund, nullptr, &SunderRules::buy_refund},
    {&mp_tkpenalty_gold, nullptr, &SunderRules::teamkill_penalty},
};

struct ModeState {
    SunderRules base;  // defaults + modes.gdf + economy.gdf
    f32 ff_direct = 0.33f;
    f32 ff_area = 0.5f;
    BuyMenu menu;
    bool loaded = false;
};

ModeState& mode_state() {
    static ModeState s;
    return s;
}

u32 gold(const grim::GdfNode& n, std::string_view key, u32 fallback) {
    const i32 v = n.get_i32(key, static_cast<i32>(fallback));
    return v < 0 ? 0u : static_cast<u32>(v);
}

void read_mode(const grim::GdfNode& m, ModeState& ms) {
    SunderRules& r = ms.base;
    r.freeze_time = m.get_f32("freeze_time", r.freeze_time);
    r.buy_time = m.get_f32("buy_time", r.buy_time);
    r.round_time = m.get_f32("round_time", r.round_time);
    r.round_end_delay = m.get_f32("round_end_delay", r.round_end_delay);
    r.plant_time = m.get_f32("plant_time", r.plant_time);
    r.rift_timer = m.get_f32("rift_timer", r.rift_timer);
    r.seal_time = m.get_f32("seal_time", r.seal_time);
    r.seal_time_sigil = m.get_f32("seal_time_sigil", r.seal_time_sigil);
    r.seal_checkpoint = m.get_f32("seal_progress_kept", r.seal_checkpoint);
    r.max_rounds = gold(m, "max_rounds", r.max_rounds);
    if (const grim::GdfNode* ot = m.find("overtime")) {
        r.overtime_max_rounds = gold(*ot, "max_rounds", r.overtime_max_rounds);
        r.overtime_start_money = gold(*ot, "start_gold", r.overtime_start_money);
    }
    if (const grim::GdfNode* ff = m.find("friendly_fire")) {
        ms.ff_direct = ff->get_f32("direct", ms.ff_direct);
        ms.ff_area = ff->get_f32("area", ms.ff_area);
    }
    if (const grim::GdfNode* menu = m.find("buy_menu")) {
        ms.menu.count = 0;
        for (const grim::GdfNode& cat : menu->children()) {
            if (ms.menu.count >= kBuyMenuCategories) break;
            BuyMenuCategory& c = ms.menu.categories[ms.menu.count++];
            c.name.assign(cat.key);
            c.count = 0;
            for (usize i = 0; i < cat.list.size() && c.count < kBuyMenuItems; ++i)
                c.items[c.count++].assign(cat.list[i]);
        }
    }
}

void read_economy(const grim::GdfNode& e, SunderRules& r) {
    r.start_money = gold(e, "start_gold", r.start_money);
    r.max_money = gold(e, "max_gold", r.max_money);
    r.overtime_start_money = gold(e, "overtime_start_gold", r.overtime_start_money);
    r.win_elimination = gold(e, "win_elimination", r.win_elimination);
    r.win_time = gold(e, "win_time_expired", r.win_time);
    r.win_eruption = gold(e, "win_rift_eruption", r.win_eruption);
    r.win_seal = gold(e, "win_seal", r.win_seal);
    r.loss_after_plant = gold(e, "covenant_lose_after_plant", r.loss_after_plant);
    r.plant_reward = gold(e, "plant_reward", r.plant_reward);
    r.seal_reward = gold(e, "seal_reward", r.seal_reward);
    r.kill_reward_default = gold(e, "kill_reward_default", r.kill_reward_default);
    r.teamkill_penalty = gold(e, "teamkill_penalty", r.teamkill_penalty);
    if (const grim::GdfNode* ladder = e.find("loss_bonus")) {
        for (usize i = 0; i < ladder->list.size() && i < kLossBonusLevels; ++i) {
            i32 v = 0;
            if (grim::parse_i32(ladder->list[i], &v) && v >= 0) r.loss_bonus[i] = static_cast<u32>(v);
        }
    }
}

// Reads one definitions file and calls fn for the named top-level block.
template <typename Fn>
void read_block(const char* path, std::string_view key, std::string_view name, Fn fn) {
    if (!grim::fs_initialized() || !grim::fs_exists(path)) return;
    grim::Result<grim::Blob> text = grim::fs_read_text(path, grim::MemTag::Temp);
    if (!text) return;
    grim::GdfDocument doc(grim::MemTag::Temp);
    if (grim::Status st = grim::gdf_parse(text->text(), path, doc); !st) {
        grim::log_warn("server: %s", st.error().message);
        return;
    }
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key == key && n.value(0) == name) fn(n);
    }
}

}  // namespace

void sv_mode_load_definitions() {
    ModeState& ms = mode_state();
    ms = ModeState{};
    read_block("defs/modes.gdf", "mode", "sunder", [&](const grim::GdfNode& n) { read_mode(n, ms); });
    read_block("defs/economy.gdf", "economy", "sunder", [&](const grim::GdfNode& n) { read_economy(n, ms.base); });
    ms.loaded = true;
}

const BuyMenu& sv_buy_menu() { return mode_state().menu; }

void sv_mode_apply_cvars(GameRules& rules) {
    ModeState& ms = mode_state();
    if (!ms.loaded) sv_mode_load_definitions();
    rules.mode = static_cast<u32>(sv_mode_from_cvar());
    if (!game_rules_sunder(rules)) return;
    rules.sunder = ms.base;
    rules.friendly_fire_direct = ms.ff_direct;
    rules.friendly_fire_area = ms.ff_area;
    rules.respawn_time = -1.0f;  // Sunder respawns players itself (warmup, round start)
    for (const RuleCvar& rc : kRuleCvars) {
        if (rc.cvar->is_default()) continue;  // the definitions decide
        if (rc.f) rules.sunder.*rc.f = rc.cvar->f();
        if (rc.u) rules.sunder.*rc.u = rc.cvar->i() < 0 ? 0u : static_cast<u32>(rc.cvar->i());
    }
    rules.archetypes = mp_archetypes.b() ? 1u : 0u;
    rules.archetype_limit = static_cast<u32>(mp_archetype_limit.i() < 1 ? 1 : mp_archetype_limit.i());
}

u32 sv_mode_cvars_modified() {
    u32 n = mp_mode.modified_count();
    for (const RuleCvar& rc : kRuleCvars) n += rc.cvar->modified_count();
    return n + mp_archetypes.modified_count() + mp_archetype_limit.modified_count();
}

GameMode sv_mode_from_cvar() {
    return grim::str_iequal(mp_mode.view(), "sunder") ? GameMode::Sunder : GameMode::Sandbox;
}

u8 sv_join_team() {
    GameWorld* w = sv_world();
    if (!w || !game_rules_sunder(w->rules())) return kTeamNone;
    const std::string_view want = mp_humanteam.view();
    if (grim::str_iequal(want, "covenant")) return kTeamCovenant;
    if (grim::str_iequal(want, "wardens")) return kTeamWardens;
    return sv_smaller_team();
}

u8 sv_smaller_team() {
    GameWorld* w = sv_world();
    if (!w) return kTeamNone;
    u32 count[kTeamCount] = {};
    for (u32 s = 0; s < kMaxPlayers; ++s) {
        if (const PlayerComponent* p = w->player(s)) ++count[p->team < kTeamCount ? p->team : 0];
    }
    return count[kTeamWardens] < count[kTeamCovenant] ? static_cast<u8>(kTeamWardens) : static_cast<u8>(kTeamCovenant);
}

}  // namespace game
