// Bot annotations of a small map (game/server/bot_annotations.h, bots.md 2):
// the two sites from the Nexus volumes, plant spots inside them, Warden
// holds that see the site, the staging point on the Covenant's path, the
// Wardens' entry; info_nav_hint points override and points off the mesh
// are dropped.
#include <doctest.h>

#include "bot_test_util.h"

using namespace game;
using btest::BotSim;

namespace {

bool inside_nexus(Vec3 p, Vec3 centre) {
    return std::fabs(p.x - centre.x) <= btest::kNexusHalf && std::fabs(p.y - centre.y) <= btest::kNexusHalf;
}

bool clear_line(const GameWorld& w, Vec3 a, Vec3 b) {
    const Vec3 up(0.0f, 0.0f, 48.0f);
    return !w.collision().trace(a + up, b + up, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
}

}  // namespace

TEST_CASE("bot annotations: sites, plant spots, holds and the staging point are derived") {
    BotSim sim;
    const BotAnnotations& a = sim.director.annotations();
    REQUIRE(a.ready());
    const BotSite* site_a = a.site('A');
    const BotSite* site_b = a.site('B');
    REQUIRE(site_a);
    REQUIRE(site_b);
    CHECK(inside_nexus(site_a->center, btest::kNexusA));
    CHECK(inside_nexus(site_b->center, btest::kNexusB));
    for (const BotSite* s : {site_a, site_b}) {
        const Vec3 nexus = s == site_a ? btest::kNexusA : btest::kNexusB;
        REQUIRE(s->plant_count >= 1);
        for (u32 i = 0; i < s->plant_count; ++i) CHECK(inside_nexus(s->plant[i].pos, nexus));
        REQUIRE(s->hold_count >= 2);
        for (u32 i = 0; i < s->hold_count; ++i) {
            CHECK(clear_line(*sim.w, s->hold[i].pos, s->center));
            CHECK(sim.w->nav().path_length(s->hold[i].pos, s->center) > 0.0f);
        }
        // The Covenant stages on its way in, short of the site; the Wardens' entry is near the site.
        const f32 stage_left = sim.w->nav().path_length(s->route[0].stage, s->center);
        CHECK(stage_left == doctest::Approx(kStageBack).epsilon(0.05));
        CHECK(sim.w->nav().path_length(a.spawn_center(kTeamCovenant), s->route[0].stage) <
              s->path_from_spawn[kTeamCovenant]);
        CHECK(sim.w->nav().path_length(s->warden_entry, s->center) == doctest::Approx(kEntryBack).epsilon(0.05));
        CHECK(s->path_from_spawn[kTeamCovenant] > s->path_from_spawn[kTeamWardens]);
    }
    CHECK(a.spawn_center(kTeamCovenant).x < -1500.0f);
    CHECK(a.spawn_center(kTeamWardens).x > 1500.0f);
    CHECK(a.hint_count() == 0);
}

TEST_CASE("bot annotations: info_nav_hint points are read, points off the mesh dropped") {
    stest::SpellsOn spells;
    // A plant spot in A, a choke at the door, a sniper spot inside the middle wall (off the mesh).
    const auto kv = btest::MapBuilder::kv;
    const std::string hints = "{\n" + kv("classname", "info_nav_hint") + kv("origin", "760 560 16") + kv("hint", "3") +
                              "}\n{\n" + kv("classname", "info_nav_hint") + kv("origin", "-1100 0 16") +
                              kv("hint", "2") + "}\n{\n" + kv("classname", "info_nav_hint") + kv("origin", "0 0 200") +
                              kv("hint", "1") + "}\n";
    const std::vector<u8> bytes = btest::build_map(true, hints);
    GameWorldConfig cfg;
    cfg.rules.mode = static_cast<u32>(GameMode::Sunder);
    auto w = stest::make_world(bytes, cfg, "hints");
    BotAnnotations a;
    a.build(*w);
    REQUIRE(a.ready());
    CHECK(a.hint_count() == 3);
    CHECK(a.dropped_count() == 1);
    CHECK(a.choke_count() == 1);
    CHECK(grim::length2d(a.choke(0).pos - Vec3(-1100, 0, 0)) < 16.0f);
    const BotSite* site_a = a.site('A');
    REQUIRE(site_a);
    REQUIRE(site_a->plant_count >= 1);
    CHECK(grim::length2d(site_a->plant[0].pos - Vec3(760, 560, 0)) < 16.0f);
}

TEST_CASE("bot annotations: Covenant cover hints are post-plant spots; the staging time counts a timed gate") {
    stest::SpellsOn spells;
    GameWorldConfig cfg;
    cfg.rules.mode = static_cast<u32>(GameMode::Sunder);
    auto w = stest::make_world(btest::gated_map(), cfg, "gated");
    BotAnnotations a;
    a.build(*w);
    REQUIRE(a.ready());
    for (const char letter : {'A', 'B'}) {
        const BotSite* site = a.site(letter);
        REQUIRE(site);
        CAPTURE(letter);
        // The Covenant cover hint 400 u west of the Nexus is a post-plant spot, not a Warden hold.
        REQUIRE(site->guard_count == 1);
        CHECK(grim::length2d(site->guard[0].pos - (site->center + Vec3(-400, 0, 0))) < 32.0f);
        for (u32 i = 0; i < site->hold_count; ++i)
            CHECK(grim::length2d(site->hold[i].pos - site->guard[0].pos) > 32.0f);
        // From the Covenant spawn through the gate (open 5 s after the freeze time, 0.5 s to rise)
        // to the staging point: at least the gate's time, plus the walk beyond it.
        CHECK(site->route[0].stage_seconds > btest::kGateDelay + 0.5f);
        CHECK(site->route[0].stage_seconds < btest::kGateDelay + 0.5f + 10.0f);
    }
}
