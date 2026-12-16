// Bot definitions: the bots.gdf parser and the built-in values (see bot_defs.h).
#include "game/server/bot_defs.h"

#include "engine/core/gdf.h"
#include "engine/core/log.h"

namespace game {

namespace {

// The built-in copy of content/defs/bots.gdf (kept equal to it by bot_defs_test).
constexpr std::string_view kBuiltin = R"GDF(
skill easy {
    reaction     0.55
    aim_error    9
    aim_floor    2.5
    track_lag    0.22
    turn_rate    170
    overshoot    0.4
    head_chance  0
    stop_chance  0
    tap_interval 0.40
    burst_time   0.30
    burst_pause  0.50
    utility      [ fog_scroll ]
}
skill normal {
    reaction     0.42
    aim_error    6
    aim_floor    1.6
    track_lag    0.15
    turn_rate    260
    overshoot    0.25
    head_chance  0.2
    stop_chance  0.5
    tap_interval 0.30
    burst_time   0.45
    burst_pause  0.35
    utility      [ fog_scroll sunburst_rune dragonfire_flask thunder_rune grave_bell ]
}
skill hard {
    reaction     0.30
    aim_error    4
    aim_floor    0.9
    track_lag    0.10
    turn_rate    380
    overshoot    0.15
    head_chance  0.45
    stop_chance  1
    tap_interval 0.22
    burst_time   0.60
    burst_pause  0.25
    utility      [ fog_scroll sunburst_rune dragonfire_flask thunder_rune grave_bell ]
}
names [ Ash Briar Cinder Dusk Ember Flint Gale Hollow Iris Jinx Kestrel Lark Moss Nettle Onyx Pike ]
buy covenant {
    primary [ stormcaller_staff fireball_staff hunters_longbow frostshard_staff hellfire_censer ]
    force   [ frostshard_staff hellfire_censer thunder_rod ]
    armour  [ ward_hood ward ]
    utility [ fog_scroll sunburst_rune thunder_rune dragonfire_flask grave_bell ]
}
buy wardens {
    primary [ arcane_lancet fireball_staff hunters_longbow frostshard_staff gale_staff ]
    force   [ frostshard_staff gale_staff thunder_rod ]
    armour  [ ward_hood ward ]
    utility [ fog_scroll sunburst_rune dragonfire_flask thunder_rune grave_bell ]
    sigil   [ sealing_sigil ]
}
)GDF";

constexpr const char* kDifficultyNames[] = {"easy", "normal", "hard"};

void read_list(const grim::GdfNode& n, const ItemTable& items, const char* source, BotItemList* out) {
    *out = BotItemList{};
    for (const std::string_view name : n.list) {
        const i32 id = items.find_id(name);
        if (id < 0) {
            grim::log_warn("%s:%u: unknown item '%.*s'", source, n.line, static_cast<int>(name.size()), name.data());
            continue;
        }
        if (out->count < kMaxBotListItems) out->ids[out->count++] = static_cast<u16>(id);
    }
}

f32 clamped(const grim::GdfNode& block, std::string_view key, f32 fallback, f32 lo, f32 hi) {
    const f32 v = block.get_f32(key, fallback);
    return v < lo ? lo : (v > hi ? hi : v);
}

void read_skill(const grim::GdfNode& n, const ItemTable& items, const char* source, BotSkill* s) {
    s->reaction = clamped(n, "reaction", s->reaction, 0.0f, 5.0f);
    s->aim_error = clamped(n, "aim_error", s->aim_error, 0.0f, 45.0f);
    s->aim_floor = clamped(n, "aim_floor", s->aim_floor, 0.0f, 20.0f);
    s->track_lag = clamped(n, "track_lag", s->track_lag, 0.0f, 2.0f);
    s->turn_rate = clamped(n, "turn_rate", s->turn_rate, 30.0f, 3600.0f);
    s->overshoot = clamped(n, "overshoot", s->overshoot, 0.0f, 1.0f);
    s->head_chance = clamped(n, "head_chance", s->head_chance, 0.0f, 1.0f);
    s->stop_chance = clamped(n, "stop_chance", s->stop_chance, 0.0f, 1.0f);
    s->tap_interval = clamped(n, "tap_interval", s->tap_interval, 0.0f, 5.0f);
    s->burst_time = clamped(n, "burst_time", s->burst_time, 0.05f, 10.0f);
    s->burst_pause = clamped(n, "burst_pause", s->burst_pause, 0.0f, 5.0f);
    if (const grim::GdfNode* u = n.find("utility")) read_list(*u, items, source, &s->utility);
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
        if (!known) {
            grim::log_warn("%s:%u: unknown buy key '%.*s'", source, c.line, static_cast<int>(c.key.size()),
                           c.key.data());
        }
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
    const grim::Status st = load(kBuiltin, "bots.gdf (built-in)", items);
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
            for (const std::string_view name : n.list) {
                if (name_count_ < kMaxBotNames) names_[name_count_++].assign(name);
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
