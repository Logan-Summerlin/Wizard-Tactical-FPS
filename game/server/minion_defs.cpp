// Minion definitions: the `minion` blocks of items.gdf (see minion_defs.h).
#include "game/server/minion_defs.h"

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace game {

namespace {

// The skeleton of content/defs/items.gdf (unit_game: minion_test keeps them equal).
constexpr std::string_view kBuiltin = R"GDF(
minion skeleton {
    display_name    "Skeleton"
    health          60
    move_speed      230
    damage          20
    attack_interval 1.0
    attack_range    64
    sight_range     600
    advance         1500
    cap_per_team    4
    kill_reward     50
    owner_kill_reward 300
    think_rate      10
    windup          0.4
    rise_time       1.0
    model           "models/characters/bone_servant"
    rise_sound      "minions/skeleton_rise"
    swing_sound     "minions/skeleton_swing"
    death_sound     "minions/skeleton_collapse"
}
)GDF";

f32 clamped(const grim::GdfNode& n, f32 fallback, f32 lo, f32 hi) {
    f32 v = fallback;
    if (!grim::parse_f32(n.value(0), &v)) return fallback;
    return v < lo ? lo : (v > hi ? hi : v);
}

// Keys of the schema the server does not read (advance: the summon says; owner_kill_reward: the
// summoning item's kill_reward pays it).
bool ignored_key(std::string_view k) { return k == "advance" || k == "owner_kill_reward"; }

void read_minion(const grim::GdfNode& n, const char* source, MinionDef& d) {
    for (const grim::GdfNode& c : n.children()) {
        const std::string_view k = c.key;
        if (k == "display_name") d.display_name.assign(c.value(0));
        else if (k == "health") d.health = clamped(c, d.health, 1.0f, 10000.0f);
        else if (k == "move_speed") d.move_speed = clamped(c, d.move_speed, 0.0f, 1000.0f);
        else if (k == "damage") d.damage = clamped(c, d.damage, 0.0f, 1000.0f);
        else if (k == "attack_interval") d.attack_interval = clamped(c, d.attack_interval, 0.05f, 30.0f);
        else if (k == "attack_range") d.attack_range = clamped(c, d.attack_range, 0.0f, 4096.0f);
        else if (k == "sight_range") d.sight_range = clamped(c, d.sight_range, 0.0f, 16384.0f);
        else if (k == "lifetime") d.lifetime = clamped(c, d.lifetime, 0.1f, 600.0f);
        else if (k == "windup") d.windup = clamped(c, d.windup, 0.0f, 10.0f);
        else if (k == "rise_time") d.rise_time = clamped(c, d.rise_time, 0.0f, 10.0f);
        else if (k == "think_rate") d.think_rate = clamped(c, d.think_rate, 1.0f, 64.0f);
        else if (k == "cap_per_team") d.cap_per_team = static_cast<u32>(clamped(c, 4.0f, 1.0f, 32.0f));
        else if (k == "kill_reward") d.kill_reward = static_cast<u32>(clamped(c, 50.0f, 0.0f, 16000.0f));
        else if (k == "model") d.model.assign(c.value(0));
        else if (k == "rise_sound") d.rise_sound.assign(c.value(0));
        else if (k == "swing_sound") d.swing_sound.assign(c.value(0));
        else if (k == "death_sound") d.death_sound.assign(c.value(0));
        else if (!ignored_key(k))
            grim::log_warn("%s:%u: minion %s: unknown key '%.*s'", source, c.line, d.name.c_str(),
                           static_cast<int>(k.size()), k.data());
    }
}

}  // namespace

grim::Status MinionTable::load(std::string_view text, const char* source_name) {
    *this = MinionTable{};
    grim::GdfDocument doc(grim::MemTag::Temp);
    GRIM_TRY(grim::gdf_parse(text, source_name, doc));
    for (const grim::GdfNode& n : doc.root().children()) {
        if (n.key != "minion") continue;
        if (count_ >= kMaxMinionDefs) {
            grim::log_warn("%s:%u: more than %u minions", source_name, n.line, kMaxMinionDefs);
            break;
        }
        MinionDef& d = defs_[count_++];
        d = MinionDef{};
        d.name.assign(n.value(0));
        d.display_name.assign(n.value(0));
        read_minion(n, source_name, d);
    }
    return {};
}

void MinionTable::load_builtin() {
    const grim::Status st = load(kBuiltin, "items.gdf minions (built-in)");
    GRIM_ASSERT(st.ok());
}

i32 MinionTable::find_id(std::string_view name) const {
    for (u32 i = 0; i < count_; ++i) {
        if (defs_[i].name.view() == name) return static_cast<i32>(i);
    }
    return -1;
}

}  // namespace game
