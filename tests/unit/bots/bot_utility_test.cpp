// Bot utility use (game/server/bot_utility.h, bots.md 6): the throw solver
// lands each utility where it aims (and its aim flies there again), and
// utilities are told apart by their definitions (a throw without gravity, the Rime Rune, is aimed
// straight at the point). That bots buy and throw
// each utility in matches is the headless check (bot_matches.py, bots.md 8).
#include <doctest.h>

#include "bot_test_util.h"
#include "engine/core/bit_equal.h"
#include "game/server/bot_utility.h"
#include "game/server/sv_combat.h"
#include "game/shared/projectile.h"
#include "game/shared/thrown.h"

using namespace game;
using btest::BotSim;

namespace {

const CastDef& cast_of(BotSim& sim, const char* name) {
    const SpellWorld* sw = sv_spell_world(*sim.w);
    REQUIRE(sw);
    const ItemSpellDef* def = sw->spells.item(static_cast<u32>(sim.w->items().find_id(name)));
    REQUIRE(def);
    return def->cast[0];
}

}  // namespace

TEST_CASE("bot utility: the kinds come from the definitions") {
    BotSim sim;
    CHECK(utility_kind(cast_of(sim, "fog_scroll")) == UtilityKind::Fog);
    CHECK(utility_kind(cast_of(sim, "sunburst_rune")) == UtilityKind::Flash);
    CHECK(utility_kind(cast_of(sim, "dragonfire_flask")) == UtilityKind::Fire);
    CHECK(utility_kind(cast_of(sim, "thunder_rune")) == UtilityKind::Blast);
    CHECK(utility_kind(cast_of(sim, "fireball_staff")) == UtilityKind::None);
}

TEST_CASE("bot utility: the solver's throws go off where they aim") {
    BotSim sim;
    SpellWorld* sw = sv_spell_world(*sim.w);
    REQUIRE(sw);
    sw->trace.use_live();
    // Open floor under a 384 u ceiling (the test map): every utility reaches 250 to 900 u.
    const Vec3 eye(-900, 600, 64);
    for (const char* name : {"fog_scroll", "sunburst_rune", "dragonfire_flask", "thunder_rune", "rime_rune"}) {
        const CastDef& cd = cast_of(sim, name);
        const f32 g = projectile_gravity(cd, sim.w->move_vars().gravity);
        for (const f32 d : {250.0f, 500.0f, 900.0f}) {
            const Vec3 target(eye.x + d, 600.0f, 0.0f);
            ThrowAim aim;
            INFO(name << " at " << d << " u");
            REQUIRE(bot_aim_throw(sw->trace, cd, g, eye, target, 160.0f, 96.0f, sim.w->tick(), kNoEntity, &aim));
            CHECK(grim::length2d(aim.lands - target) <= 160.0f);
            // The aim it returns flies there again (the same flight the server runs).
            const Vec3 dir = grim::angles_forward(grim::Angles(aim.pitch, aim.yaw, 0.0f));
            const f32 v = cd.speed * cd.thrown.strength[static_cast<u32>(aim.strength)];
            const ThrownBody body = thrown_launch(eye, dir, v, Vec3(), g, sim.w->tick() * kSubTicks);
            Vec3 again;
            REQUIRE(thrown_simulate(sw->trace, cd.thrown, g, body, sim.w->tick(), kNoEntity, &again));
            CHECK(grim::bit_equal(again, aim.lands));
        }
        // Out of reach (beyond a long throw under this ceiling): no lineup. A throw that flies
        // straight (the Rime Rune, no gravity) has no such reach.
        if (!(g > 0.0f)) continue;
        ThrowAim far;
        CHECK_FALSE(bot_aim_throw(sw->trace, cd, g, eye, Vec3(eye.x + 2800.0f, 600.0f, 0.0f), 160.0f, 96.0f,
                                  sim.w->tick(), kNoEntity, &far));
    }
}
