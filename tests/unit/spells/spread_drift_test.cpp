// Spread and Arcane Drift of every item (MVP M2; D-14, D-19) against
// tests/golden/spells/spread_drift.golden: per cast the spread cone of each
// movement state (and the first-cast and zoomed cones), draw and zoom, a
// seeded sample of eight spread directions per state, and every drift
// pattern. A definition or rule change shows as a text diff of the golden.
//
//   grim_tests_spells -tc="spread and drift*"                    compare
//   grim_tests_spells -tc="spread and drift*" --update-goldens    rewrite (design sign-off only;
//                                                                 commit with Golden-Update)
#include <doctest.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <string>

#include "engine/core/rng.h"
#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"
#include "game/shared/spell_cast.h"
#include "game/shared/spell_defs.h"
#include "test_support.h"

using namespace game;

namespace {

std::string read_text(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    std::string text;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, n);
    std::fclose(f);
    return text;
}

void appendf(std::string& out, const char* fmt, ...) GRIM_PRINTF_FMT(2, 3);
void appendf(std::string& out, const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    out += buf;
}

// The direction's offset from forward (+x) in degrees: yaw left, pitch up.
void append_dir(std::string& out, grim::Vec3 d) {
    appendf(out, " %.4f,%.4f", static_cast<double>(grim::rad_to_deg(std::atan2(d.y, d.x))),
            static_cast<double>(grim::rad_to_deg(std::atan2(d.z, std::sqrt(d.x * d.x + d.y * d.y)))));
}

void append_cast(std::string& out, const char* name, const CastDef& c) {
    appendf(out, "  %s %s", name, cast_delivery_name(c.delivery));
    for (u32 s = 0; s < static_cast<u32>(SpellMoveState::Count); ++s) {
        appendf(out, " %s=%.3f", spell_move_state_name(static_cast<SpellMoveState>(s)),
                static_cast<double>(spell_spread(c, static_cast<SpellMoveState>(s), false)));
    }
    if (c.has_first_cast)
        appendf(out, " first=%.3f@%.2fs", static_cast<double>(c.first_cast_spread),
                static_cast<double>(c.first_cast_idle));
    if (c.has_spread_zoomed) {
        appendf(out, " zoomed=%.3f/%.3f", static_cast<double>(spell_spread(c, SpellMoveState::Stand, false, true)),
                static_cast<double>(spell_spread(c, SpellMoveState::Run, false, true)));
    }
    if (c.draw.time > 0.0f) {
        appendf(out, " draw=%.2f/%.2f speed_min=%.0f damage_min=%.0f", static_cast<double>(c.draw.time),
                static_cast<double>(c.draw.min_time), static_cast<double>(c.draw.speed_min),
                static_cast<double>(c.draw.damage_min));
    }
    if (c.zoom.count) {
        out += " zoom=";
        for (u32 z = 0; z < c.zoom.count; ++z)
            appendf(out, z ? ",%.2f" : "%.2f", static_cast<double>(c.zoom.levels[z]));
        if (c.zoom.glint) out += " glint";
    }
    if (c.pellets > 1) appendf(out, " pellets=%u cone=%.2f", c.pellets, static_cast<double>(c.cone_angle));
    out += "\n";
    // Eight seeded directions per state (the same stream for every item: compare items by eye).
    for (u32 s = 0; s < static_cast<u32>(SpellMoveState::Count); ++s) {
        const f32 spread = spell_spread(c, static_cast<SpellMoveState>(s), false);
        if (!(spread > 0.0f)) continue;
        grim::Rng rng(0x5350524541440000ull + s);  // "SPREAD"
        appendf(out, "    sample %s", spell_move_state_name(static_cast<SpellMoveState>(s)));
        for (u32 k = 0; k < 8; ++k) {
            append_dir(out,
                       spell_spread_dir(grim::Vec3(1, 0, 0), grim::Vec3(0, -1, 0), grim::Vec3(0, 0, 1), spread, rng));
        }
        out += "\n";
    }
}

std::string build_golden(const ItemTable& items, const SpellTable& spells) {
    std::string out =
        "# spread_drift.golden -- spread and Arcane Drift of every item (tests/unit/spells/spread_drift_test.cpp).\n"
        "# Generated from content/defs/items.gdf by grim_tests_spells --update-goldens; do not edit by hand.\n"
        "# Spread: cone half-angle in degrees per movement state. Samples: yaw,pitch offsets in degrees.\n";
    for (u32 i = 0; i < items.count(); ++i) {
        const ItemSpellDef* def = spells.item(i);
        if (!def) continue;
        appendf(out, "item %s\n", items.at(i).name.c_str());
        if (def->cast[0].defined) append_cast(out, "primary", def->cast[0]);
        if (def->cast[1].defined) append_cast(out, "alt", def->cast[1]);
        for (const CastDef& c : def->cast) {
            if (const DriftPattern* d = c.defined ? spells.drift(c.drift) : nullptr) {
                appendf(out, "  drift %s\n", d->name.c_str());
            }
        }
    }
    for (u32 i = 0; i < spells.drift_count(); ++i) {
        const DriftPattern& d = *spells.drift(static_cast<i32>(i));
        appendf(out, "drift %s punch=%.2f wander=%.2f recovery=%.2f points=%u\n ", d.name.c_str(),
                static_cast<double>(d.view_punch), static_cast<double>(d.wander), static_cast<double>(d.recovery),
                d.count);
        for (u32 k = 0; k < d.count; ++k) {
            appendf(out, " %.2f,%.2f", static_cast<double>(d.up[k]), static_cast<double>(d.right[k]));
        }
        out += "\n";
    }
    return out;
}

}  // namespace

TEST_CASE("spread and drift: every item matches tests/golden/spells/spread_drift.golden") {
    const std::string defs = read_text(grim_test::source_path("content/defs/items.gdf"));
    REQUIRE(!defs.empty());
    auto items = std::make_unique<ItemTable>();
    auto spells = std::make_unique<SpellTable>();
    REQUIRE(items->load_gdf(defs, "items.gdf").ok());
    REQUIRE(spells->load_gdf(defs, "items.gdf", *items).ok());
    const std::string actual = build_golden(*items, *spells);
    const std::string path = grim_test::source_path("tests/golden/spells/spread_drift.golden");
    if (grim_test::g_update_goldens) {
        std::FILE* f = std::fopen(path.c_str(), "wb");
        REQUIRE(f);
        std::fwrite(actual.data(), 1, actual.size(), f);
        std::fclose(f);
        MESSAGE("rewrote " << path);
    }
    const std::string expected = read_text(path);
    REQUIRE_MESSAGE(!expected.empty(), "missing " << path << " (run with --update-goldens)");
    // Compare line by line so a failure names the item.
    size_t a = 0, b = 0;
    u32 line = 1;
    while (a < expected.size() || b < actual.size()) {
        const size_t ea = expected.find('\n', a);
        const size_t eb = actual.find('\n', b);
        const std::string le = expected.substr(a, ea == std::string::npos ? std::string::npos : ea - a);
        const std::string la = actual.substr(b, eb == std::string::npos ? std::string::npos : eb - b);
        INFO("line " << line);
        REQUIRE(le == la);
        if (ea == std::string::npos || eb == std::string::npos) {
            CHECK(ea == eb);
            break;
        }
        a = ea + 1;
        b = eb + 1;
        ++line;
    }
}

TEST_CASE("spread and drift: the accurate-speed threshold has a 0.5 u/s tolerance (D-14)") {
    const MoveVars vars = move_vars_default();
    const f32 item_speed = 250.0f;
    const f32 accurate = item_speed * kAccurateSpeedFraction;
    PmoveState pm = pmove_spawn_state(grim::Vec3(0, 0, 40));
    pm.flags |= kPmOnGround;
    auto state_at = [&](f32 speed) {
        pm.velocity = grim::Vec3(speed, 0, 0);
        return spell_move_state(pm, item_speed, vars);
    };
    CHECK(state_at(accurate) == SpellMoveState::Stand);
    CHECK(state_at(accurate + 0.49f) == SpellMoveState::Stand);  // counter-strafe overshoot still accurate
    CHECK(state_at(accurate + 0.51f) == SpellMoveState::Walk);
    CHECK(state_at(item_speed) == SpellMoveState::Run);
    pm.flags &= ~static_cast<u32>(kPmOnGround);
    CHECK(state_at(0.0f) == SpellMoveState::Air);
}
