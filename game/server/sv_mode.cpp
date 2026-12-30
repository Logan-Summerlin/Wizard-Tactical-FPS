// The server host's game-mode settings: the mode cvar, the Sunder rules built from defs/modes.gdf and defs/economy.gdf
// with the mp_* cvars on top, the buy menu, and the team a joining player gets. The world never reads cvars:
// sv_rules_from_cvars() copies these values into GameRules (recorded by demos).
#include <iterator>
#include <span>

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

// The cvars of the Sunder rules table (GAME_SUNDER_RULES), and the rule each one sets.
#define GAME_RULE_CVAR(type, field, def, lo, hi, file, key, cvar, help) \
    grim::Cvar(cvar, #def, grim::CVAR_SERVER, help, lo, hi),
#define GAME_RULE_CVAR_INDEX(type, field, ...) kSunderRule_##field,
#define GAME_RULE_NO_CVAR(...)
grim::Cvar g_rule_cvars[] = {GAME_SUNDER_RULES(GAME_RULE_CVAR, GAME_RULE_NO_CVAR, GAME_RULE_NO_CVAR)};
constexpr SunderRuleIndex kCvarRules[] = {
    GAME_SUNDER_RULES(GAME_RULE_CVAR_INDEX, GAME_RULE_NO_CVAR, GAME_RULE_NO_CVAR)};
#undef GAME_RULE_CVAR
#undef GAME_RULE_CVAR_INDEX
#undef GAME_RULE_NO_CVAR
static_assert(std::size(g_rule_cvars) == std::size(kCvarRules), "one rule per cvar");

// Archetypes: off unless asked for, so scripted runs and tests play the Classic rule set; server.cfg and the main
// menu's Play Offline turn them on.
grim::Cvar mp_archetypes("mp_archetypes", "0", grim::CVAR_SERVER,
                         "Archetypes: passives and signature spells (0 = the Classic rule set)", 0.0f, 1.0f);
grim::Cvar mp_archetype_limit("mp_archetype_limit", "3", grim::CVAR_SERVER,
                              "Players of one team that may share an archetype", 1.0f, 5.0f);

struct ModeState {
    SunderRules base;  // defaults + modes.gdf + economy.gdf
    f32 ff_direct = 0.33f;
    f32 ff_area = 0.5f;
    BuyMenu menu;
};

ModeState& mode_state() {
    static ModeState s;
    return s;
}

// One number of a definition file.
bool read_number(const char* source, const grim::GdfNode& n, std::string_view text, f32* out) {
    if (grim::parse_f32(text, out) && grim::is_finite(*out)) return true;
    grim::log_warn("%s:%u: '%.*s' needs a number, not '%.*s'", source, n.line, static_cast<int>(n.key.size()),
                   n.key.data(), static_cast<int>(text.size()), text.data());
    return false;
}

// `n` as a rule of `file`. False when the table has no such key.
bool read_rule(const char* source, RuleFile file, const grim::GdfNode& n, SunderRules& r) {
    const SunderRuleIndex rule = sunder_rule_find(file, n.key);
    if (rule == kSunderRuleCount) return false;
    const SunderRuleInfo& info = sunder_rule_info(rule);
    const std::span<const std::string_view> values = info.count > 1 ? n.list : n.values;
    if (values.size() != info.count) {
        grim::log_warn("%s:%u: '%.*s' needs %u value(s), not %u", source, n.line, static_cast<int>(n.key.size()),
                       n.key.data(), info.count, static_cast<u32>(values.size()));
    }
    for (u32 i = 0; i < info.count && i < values.size(); ++i) {
        f32 v = 0.0f;
        if (!read_number(source, n, values[i], &v)) continue;
        if (v < info.min_value || v > info.max_value) {
            grim::log_warn("%s:%u: '%.*s' %g is outside %g to %g", source, n.line, static_cast<int>(n.key.size()),
                           n.key.data(), static_cast<double>(v), static_cast<double>(info.min_value),
                           static_cast<double>(info.max_value));
        }
        sunder_rule_set(r, rule, i, v);
    }
    return true;
}

void read_friendly_fire(const char* source, const grim::GdfNode& block, ModeState& ms) {
    for (const grim::GdfNode& n : block.children()) {
        f32* const out = n.key == "direct" ? &ms.ff_direct : (n.key == "area" ? &ms.ff_area : nullptr);
        f32 v = 0.0f;
        if (!out) {
            grim::gdf_warn_unknown_key(source, n, "friendly_fire");
        } else if (read_number(source, n, n.value(0), &v)) {
            *out = v;
        }
    }
}

void read_buy_menu(const char* source, const grim::GdfNode& block, BuyMenu& menu) {
    menu.count = 0;
    for (const grim::GdfNode& cat : block.children()) {
        if (menu.count >= kBuyMenuCategories) {
            grim::log_warn("%s:%u: more than %u buy menu categories", source, cat.line, kBuyMenuCategories);
            return;
        }
        BuyMenuCategory& c = menu.categories[menu.count++];
        c.name.assign(cat.key);
        c.count = 0;
        if (cat.list.size() > kBuyMenuItems) {
            grim::log_warn("%s:%u: more than %u items in one buy menu category", source, cat.line, kBuyMenuItems);
        }
        for (usize i = 0; i < cat.list.size() && c.count < kBuyMenuItems; ++i) c.items[c.count++].assign(cat.list[i]);
    }
}

void read_mode(const char* source, const grim::GdfNode& block, ModeState& ms) {
    for (const grim::GdfNode& n : block.children()) {
        if (n.key == "friendly_fire") read_friendly_fire(source, n, ms);
        else if (n.key == "buy_menu") read_buy_menu(source, n, ms.menu);
        else if (!read_rule(source, RuleFile::Mode, n, ms.base)) grim::gdf_warn_unknown_key(source, n, "mode sunder");
    }
}

void read_economy(const char* source, const grim::GdfNode& block, ModeState& ms) {
    for (const grim::GdfNode& n : block.children()) {
        if (!read_rule(source, RuleFile::Economy, n, ms.base)) grim::gdf_warn_unknown_key(source, n, "economy sunder");
    }
}

// Reads the top-level block `key sunder` of a definition file into `ms`. A missing file leaves the defaults.
grim::Status read_file(const char* path, std::string_view key, ModeState& ms,
                       void (*read)(const char*, const grim::GdfNode&, ModeState&)) {
    if (!grim::fs_initialized() || !grim::fs_exists(path)) return {};
    grim::Result<grim::Blob> text = grim::fs_read_text(path, grim::MemTag::Temp);
    if (!text) return text.error();
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text->text(), path, doc));
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key == key && n.value(0) == "sunder") read(path, n, ms);
    }
    return {};
}

}  // namespace

grim::Status sv_mode_load_definitions() {
    ModeState fresh;
    GRIM_TRY(read_file("defs/modes.gdf", "mode", fresh, read_mode));
    GRIM_TRY(read_file("defs/economy.gdf", "economy", fresh, read_economy));
    mode_state() = fresh;
    return {};
}

const BuyMenu& sv_buy_menu() { return mode_state().menu; }

void sv_mode_apply_cvars(GameRules& rules) {
    const ModeState& ms = mode_state();
    rules.mode = static_cast<u32>(sv_mode_from_cvar());
    if (!game_rules_sunder(rules)) return;
    rules.sunder = ms.base;
    rules.friendly_fire_direct = ms.ff_direct;
    rules.friendly_fire_area = ms.ff_area;
    rules.respawn_time = -1.0f;  // Sunder respawns players itself (warmup, round start)
    for (usize i = 0; i < std::size(g_rule_cvars); ++i) {
        // A cvar nobody set leaves the definitions; one set to its default value overrides them like any other.
        if (g_rule_cvars[i].is_set()) sunder_rule_set(rules.sunder, kCvarRules[i], 0, g_rule_cvars[i].f());
    }
    rules.archetypes = mp_archetypes.b() ? 1u : 0u;
    rules.archetype_limit = static_cast<u32>(mp_archetype_limit.i() < 1 ? 1 : mp_archetype_limit.i());
}

u32 sv_mode_cvars_modified() {
    u32 n = mp_mode.modified_count() + mp_archetypes.modified_count() + mp_archetype_limit.modified_count();
    // is_set changes without the value (set to the default, reset), so it counts too; 31 keeps the terms apart.
    for (const grim::Cvar& c : g_rule_cvars) n = n * 31u + c.modified_count() * 2u + (c.is_set() ? 1u : 0u);
    return n;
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
