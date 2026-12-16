// The Sunder bot brain on a test map (game/server/bot_sunder.h, bots.md 5):
// a lone carrier walks through the spawn door, past the training dummy and
// around the wall to plant; five a side queue through one door without
// getting stuck and finish a match; the same seed plays the same match.
#include <doctest.h>

#include "bot_test_util.h"
#include "engine/core/bit_equal.h"

using namespace game;
using btest::BotSim;

namespace {

constexpr u32 kTenSeconds = 64 * 10;

}  // namespace

TEST_CASE("bot sunder: a lone Covenant bot carries the seed through the door and plants") {
    BotSim sim;
    const u32 slot = static_cast<u32>(sim.add("carrier", kTeamCovenant));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
    // It holds the seed (the only Covenant player) and walks to a site: the
    // door, the dummy and the middle wall are in the way.
    REQUIRE(sim.until(MatchPhase::RiftPlanted, 64 * 60));
    const PlayerComponent* p = sim.w->player(slot);
    REQUIRE(p);
    CHECK(p->alive);
    CHECK(sim.w->nexus_site_at(
              grim::Bounds{p->pm.origin + pmove_hull_mins(p->pm), p->pm.origin + pmove_hull_maxs(p->pm)}) != 0);
    const SunderBot& bot = sim.director.bot(slot);
    CHECK(bot.stats().plants_started >= 1);
    CHECK(bot.stats().stuck_reports == 0);
    CHECK(bot.stats().max_stuck_ticks < kTenSeconds);
}

TEST_CASE("bot sunder: five a side finish a short match with no bot stuck") {
    BotSim sim;
    for (int i = 0; i < 5; ++i) sim.add("c", kTeamCovenant);
    for (int i = 0; i < 5; ++i) sim.add("w", kTeamWardens);
    REQUIRE(sim.until(MatchPhase::MatchEnd, 64 * 60 * 12));
    const SunderState& s = sim.s();
    CHECK(s.score[kTeamCovenant] + s.score[kTeamWardens] >= 3);
    u32 buys = 0;
    u32 casts = 0;
    for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
        if (!sim.director.has_bot(slot)) continue;
        const BotRunStats& st = sim.director.bot(slot).stats();
        CAPTURE(slot);
        CHECK(st.stuck_reports == 0);
        buys += st.buys;
        casts += st.casts;
    }
    CHECK(sim.max_stuck_ticks() < kTenSeconds);
    CHECK(buys > 0);
    CHECK(casts > 0);
}

TEST_CASE("bot sunder: the same seed plays the same match") {
    const auto play = [](u64 seed) {
        BotSim sim(btest::short_rules(), true, seed);
        for (int i = 0; i < 3; ++i) sim.add("c", kTeamCovenant);
        for (int i = 0; i < 3; ++i) sim.add("w", kTeamWardens);
        sim.step(64 * 40);
        std::vector<Vec3> out;
        for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
            const PlayerComponent* p = sim.w->player(slot);
            if (p) out.push_back(p->pm.origin);
        }
        out.push_back(Vec3(static_cast<f32>(sim.s().round_number), static_cast<f32>(sim.s().score[kTeamCovenant]),
                           static_cast<f32>(sim.s().score[kTeamWardens])));
        return out;
    };
    const std::vector<Vec3> a = play(3);
    const std::vector<Vec3> b = play(3);
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) CHECK(grim::bit_equal(a[i], b[i]));
}
