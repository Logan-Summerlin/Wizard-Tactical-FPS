// Damage and time to kill of every item (MVP M2) against the generated
// docs/design/ttk-tables.md (sections 3-5: no ward, ward, ward + hood): the
// item definitions of content/defs/items.gdf go through the engine's own
// damage rule (hit_group_multiplier, damage_apply_ward), so a definition, a
// damage rule or a table that drifts apart fails here. Each row's first
// number is compared: hits, darts (bursts), pellets of a one-blast kill or
// blasts, beam ticks.
#include <doctest.h>

#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "game/shared/damage.h"
#include "game/shared/items.h"
#include "game/shared/spell_defs.h"
#include "test_support.h"

using namespace game;

namespace {

std::string read_text(const char* rel) {
    const std::string path = grim_test::source_path(rel);
    std::FILE* f = std::fopen(path.c_str(), "rb");
    REQUIRE(f);
    std::string text;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, n);
    std::fclose(f);
    return text;
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(' ');
    const size_t b = s.find_last_not_of(' ');
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// Table rows of one "## <n>." section: item label -> the four cells (head, chest, stomach, legs).
std::map<std::string, std::vector<std::string>> parse_section(const std::string& md, const std::string& heading) {
    std::map<std::string, std::vector<std::string>> rows;
    size_t pos = md.find("\n" + heading);
    REQUIRE(pos != std::string::npos);
    pos = md.find("\n| Item", pos);
    REQUIRE(pos != std::string::npos);
    pos = md.find('\n', md.find('\n', pos + 1) + 1);  // skip the header and the separator
    while (pos != std::string::npos && pos + 1 < md.size() && md[pos + 1] == '|') {
        const size_t end = md.find('\n', pos + 1);
        const std::string line = md.substr(pos + 1, end - pos - 1);
        std::vector<std::string> cells;
        size_t a = 1;
        for (size_t b; (b = line.find('|', a)) != std::string::npos; a = b + 1)
            cells.push_back(trim(line.substr(a, b - a)));
        if (cells.size() == 5) rows[cells[0]] = {cells[1], cells[2], cells[3], cells[4]};
        pos = end;
    }
    return rows;
}

u32 first_number(const std::string& cell) {
    u32 n = 0;
    for (char c : cell) {
        if (c < '0' || c > '9') break;
        n = n * 10u + static_cast<u32>(c - '0');
    }
    return n;
}

// "1 blast (5/8 pellets)" -> 5; otherwise the leading count.
u32 expected_count(const std::string& cell) {
    const size_t paren = cell.find("(");
    if (cell.rfind("1 blast", 0) == 0 && paren != std::string::npos) return first_number(cell.substr(paren + 1));
    return first_number(cell);
}

struct Target {
    f32 ward = 0.0f;
    bool hood = false;
};

// Hits of `damage` (in groups of `per_volley`) until the target dies. One-volley kills return the
// hits that volley needed (pellets); otherwise the volleys.
u32 hits_to_kill(f32 damage, u8 group, f32 head_mult, f32 ward_pen, Target t, u32 per_volley) {
    f32 health = 100.0f;
    f32 ward = t.ward;
    const f32 raw = damage * (group == kHitGeneric ? 1.0f : hit_group_multiplier(group, head_mult));
    for (u32 hit = 1; hit <= 400; ++hit) {
        damage_apply_ward(raw, group, ward_pen, t.hood, &health, &ward);
        if (health <= 0.0f) return hit <= per_volley || per_volley == 1 ? hit : (hit + per_volley - 1) / per_volley;
    }
    return 0;
}

struct RowSpec {
    const char* label;  // as in the table
    const char* item;
    u32 cast;  // 0 primary, 1 alt
};

constexpr RowSpec kRows[] = {
    {"Dagger (slash) †", "dagger", 0},
    {"Dagger (stab) †", "dagger", 1},
    {"Arming Sword (slash) †", "arming_sword", 0},
    {"Arming Sword (overhead) †", "arming_sword", 1},
    {"Hex Wand", "hex_wand", 0},
    {"Warden Wand", "warden_wand", 0},
    {"Arcane Darts", "arcane_darts", 0},
    {"Hand Crossbow", "hand_crossbow", 0},
    {"Thunder Rod", "thunder_rod", 0},
    {"Frostshard Staff", "frostshard_staff", 0},
    {"Hellfire Censer", "hellfire_censer", 0},
    {"Gale Staff", "gale_staff", 0},
    {"Hunter's Longbow", "hunters_longbow", 0},
    {"Fireball Staff (direct) †", "fireball_staff", 0},
    {"Stormcaller Staff", "stormcaller_staff", 0},
    {"Arcane Lancet", "arcane_lancet", 0},
    {"Chain Lightning Tome", "chain_lightning_tome", 0},
    {"Void Lance", "void_lance", 0},
};

}  // namespace

TEST_CASE("ttk: every item's shots to kill match docs/design/ttk-tables.md (no ward, ward, ward + hood)") {
    const std::string defs = read_text("content/defs/items.gdf");
    auto items = std::make_unique<ItemTable>();
    auto spells = std::make_unique<SpellTable>();
    REQUIRE(items->load_gdf(defs, "items.gdf").ok());
    REQUIRE(spells->load_gdf(defs, "items.gdf", *items).ok());
    const std::string md = read_text("docs/design/ttk-tables.md");
    struct Section {
        const char* heading;
        Target target;
    };
    const Section sections[] = {
        {"## 3. Shots to kill and TTK: No ward", {0.0f, false}},
        {"## 4. Shots to kill and TTK: Ward (body only)", {100.0f, false}},
        {"## 5. Shots to kill and TTK: Ward + Hood", {100.0f, true}},
    };
    const u8 groups[4] = {kHitHead, kHitChest, kHitStomach, kHitLeg};
    u32 compared = 0;
    for (const Section& sec : sections) {
        const auto rows = parse_section(md, sec.heading);
        for (const RowSpec& spec : kRows) {
            INFO(std::string(sec.heading) << " / " << std::string(spec.label));
            const auto row = rows.find(spec.label);
            REQUIRE(row != rows.end());
            const i32 id = items->find_id(spec.item);
            REQUIRE(id >= 0);
            const ItemSpellDef* def = spells->item(static_cast<u32>(id));
            REQUIRE(def);
            const CastDef& cast = def->cast[spec.cast];
            REQUIRE(cast.defined);
            const u32 volley = cast.pellets > 1 ? cast.pellets : 1u;
            for (u32 g = 0; g < 4; ++g) {
                INFO("column " << g << ": " << row->second[g]);
                const u8 group = cast.hit_groups ? groups[g] : static_cast<u8>(kHitGeneric);
                // A direct projectile hit also takes the splash at its centre (the Fireball: 65 + 55).
                const f32 damage = cast.damage + (cast.splash.radius > 0.0f ? cast.splash.damage : 0.0f);
                const u32 got = hits_to_kill(damage, group, cast.headshot_mult, cast.ward_pen, sec.target, volley);
                CHECK(got == expected_count(row->second[g]));
                ++compared;
            }
        }
    }
    CHECK(compared == 3u * 4u * (sizeof(kRows) / sizeof(kRows[0])));
}
