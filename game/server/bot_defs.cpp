// Bot definitions: the bots.gdf parser and the built-in values (see bot_defs.h).
#include "game/server/bot_defs.h"

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/math.h"
#include "engine/core/string_util.h"
#include "game/shared/builtin_defs.h"

namespace game {

namespace {

struct SkillSetting {
    std::string_view key;
    f32 BotSkill::*member;
    f32 lo, hi;
};
// The numbers of a `skill` block; BotSkill says what each means.
constexpr SkillSetting kSkillSettings[] = {
    {"reaction", &BotSkill::reaction, 0.0f, 5.0f},         {"aim_error", &BotSkill::aim_error, 0.0f, 45.0f},
    {"aim_floor", &BotSkill::aim_floor, 0.0f, 20.0f},      {"track_lag", &BotSkill::track_lag, 0.0f, 2.0f},
    {"turn_rate", &BotSkill::turn_rate, 30.0f, 3600.0f},   {"overshoot", &BotSkill::overshoot, 0.0f, 1.0f},
    {"head_chance", &BotSkill::head_chance, 0.0f, 1.0f},   {"stop_chance", &BotSkill::stop_chance, 0.0f, 1.0f},
    {"tap_interval", &BotSkill::tap_interval, 0.0f, 5.0f},
};

constexpr const char* kDifficultyNames[] = {"easy", "normal", "hard"};

void read_list(const grim::GdfNode& n, const ItemTable& items, const char* source, BotItemList* out) {
    *out = BotItemList{};
    for (const std::string_view name : n.list) {
        const i32 id = items.find_id(name);
        if (id < 0) {
            grim::log_warn("%s:%u: unknown item '%.*s'", source, n.line, static_cast<int>(name.size()), name.data());
            continue;
        }
        if (out->count >= kMaxBotListItems) {
            grim::log_warn("%s:%u: more than %u items, the rest are ignored", source, n.line, kMaxBotListItems);
            return;
        }
        out->ids[out->count++] = static_cast<u16>(id);
    }
}

bool read_skill_number(const grim::GdfNode& n, const char* source, BotSkill* s) {
    for (const SkillSetting& k : kSkillSettings) {
        if (n.key != k.key) continue;
        f32 v = 0.0f;
        if (!grim::parse_f32(n.value(0), &v) || !grim::is_finite(v)) {
            grim::log_warn("%s:%u: '%.*s' needs a number", source, n.line, static_cast<int>(n.key.size()),
                           n.key.data());
        } else {
            s->*k.member = grim::clamp(v, k.lo, k.hi);
        }
        return true;
    }
    return false;
}

void read_skill(const grim::GdfNode& block, const ItemTable& items, const char* source, BotSkill* s) {
    for (const grim::GdfNode& n : block.children()) {
        if (n.key == "utility") read_list(n, items, source, &s->utility);
        else if (!read_skill_number(n, source, s)) grim::gdf_warn_unknown_key(source, n, "skill");
    }
}

void read_buy(const grim::GdfNode& n, const ItemTable& items, const char* source, BotBuyList* b) {
    struct Field {
        std::string_view key;
        BotItemList* list;
    };
    const Field fields[] = {{"primary", &b->primary},
                            {"force", &b->force},
                            {"armour", &b->armour},
                            {"utility", &b->utility},
                            {"sigil", &b->sigil}};
    for (const grim::GdfNode& c : n.children()) {
        bool known = false;
        for (const Field& f : fields) {
            if (c.key != f.key) continue;
            read_list(c, items, source, f.list);
            known = true;
        }
        if (!known) grim::gdf_warn_unknown_key(source, c, "buy");
    }
}

}  // namespace

const char* bot_difficulty_name(BotDifficulty d) {
    const u32 i = static_cast<u32>(d);
    return i < static_cast<u32>(BotDifficulty::Count) ? kDifficultyNames[i] : "?";
}

const BotSkill& BotDefs::skill(BotDifficulty d) const {
    const u32 i = static_cast<u32>(d);
    return skills_[i < static_cast<u32>(BotDifficulty::Count) ? i : 1];
}

void BotDefs::load_builtin(const ItemTable& items) {
    const grim::Status st = load(builtin_bots_gdf(), "bots.gdf (built-in)", items);
    GRIM_ASSERT(st.ok());
}

grim::Status BotDefs::load(std::string_view text, const char* source_name, const ItemTable& items) {
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    *this = BotDefs{};
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key == "skill") {
            bool known = false;
            for (u32 d = 0; d < static_cast<u32>(BotDifficulty::Count); ++d) {
                if (n.value(0) != kDifficultyNames[d]) continue;
                read_skill(n, items, source_name, &skills_[d]);
                known = true;
            }
            if (!known) grim::log_warn("%s:%u: unknown skill level", source_name, n.line);
        } else if (n.key == "names") {
            for (const grim::GdfNode& c : n.children()) {
                if (c.key != "list") grim::gdf_warn_unknown_key(source_name, c, "names");
                for (const std::string_view name : c.list) {
                    if (name_count_ < kMaxBotNames) names_[name_count_++].assign(name);
                }
            }
        } else if (n.key == "buy") {
            const std::string_view side = n.value(0);
            if (side != "covenant" && side != "wardens") {
                grim::log_warn("%s:%u: buy expects covenant or wardens", source_name, n.line);
                continue;
            }
            read_buy(n, items, source_name, &buy_[side == "wardens" ? 1 : 0]);
        } else {
            grim::log_warn("%s:%u: unknown key '%.*s'", source_name, n.line, static_cast<int>(n.key.size()),
                           n.key.data());
        }
    }
    return {};
}

}  // namespace game
