// The Sunder bot brain on a test map (game/server/bot_sunder.h, bots.md 5):
// a lone carrier walks through the spawn door, past the training dummy and
// around the wall to plant; five a side queue through one door without
// getting stuck and finish a match; the same seed plays the same match; a wall in the
// way turns the walk along it (the doorway regression on ashford_mvp).
#include <doctest.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "bot_test_util.h"
#include "engine/core/bit_equal.h"
#include "game/server/bot_routes.h"
#include "game/server/sv_minions.h"
#include "game/server/sv_spell.h"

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

TEST_CASE("bot sunder: a wall in the way turns the walk along it, at the same length") {
    BotSim sim;
    const i32 slot = sim.w->add_player("p", kTeamCovenant, false);
    REQUIRE(slot >= 0);
    // 1 u west of the middle wall's west face (x -64).
    stest::place(*sim.w, static_cast<u32>(slot), Vec3(-btest::kWallHalf - 17.0f, 0.0f, 40.0f));
    const PlayerComponent& p = *sim.w->player(static_cast<u32>(slot));
    const Vec3 into(100.0f, 30.0f, 0.0f);
    const Vec3 along = bot_slide_along_walls(*sim.w, p, into);
    CHECK(grim::abs(along.x) < 0.01f);
    CHECK(along.y > 0.0f);
    CHECK(grim::length2d(along) == doctest::Approx(grim::length2d(into)));
    // Away from the wall, along it, or straight into it (nothing to slide along): unchanged.
    for (const Vec3 d : {Vec3(-100, 30, 0), Vec3(0, 100, 0), Vec3(100, 0, 0)}) {
        CAPTURE(d);
        CHECK(grim::bit_equal(bot_slide_along_walls(*sim.w, p, d), d));
    }
}

TEST_CASE("bot sunder: a bot pressed against a wall beside a doorway walks through it (needs ashford_mvp)") {
    // Regression (headless matches on ashford_mvp): a bot pressed against the chapel's wall next to
    // its doorway walked straight at the next path corner beyond it; pmove slid it along the wall at
    // a crawl and the bot reported being stuck for 10 s. It now walks along the wall.
    const std::string path = btest::find_compiled_map("ashford_mvp");
    if (path.empty()) {
        if (std::getenv("GRIM_MAP_RULES_REQUIRED")) FAIL("no compiled ashford_mvp.gbsp (set GRIM_MAP_RULES_BASE)");
        MESSAGE("skipping: no compiled ashford_mvp.gbsp (tools/build_content.py, or set GRIM_MAP_RULES_BASE)");
        return;
    }
    std::vector<u8> bytes;
    REQUIRE(btest::read_bytes(path, &bytes));
    const auto walk = [&bytes](bool slide) {
        const std::unique_ptr<GameWorld> w = stest::make_world(bytes, GameWorldConfig(), "ashford_mvp");
        const i32 s = w->add_player("p", kTeamWardens, false);
        REQUIRE(s >= 0);
        const u32 slot = static_cast<u32>(s);
        PlayerComponent* p = w->player(slot);
        p->pm = pmove_spawn_state(Vec3(1266.89f, 1296.031f, 36.031f));  // where the bot stood stuck
        w->entity(w->player_handle(slot))->origin = p->pm.origin;
        const Vec3 corner(1376.0f, 1024.0f, 36.0f);  // its next path corner, through the doorway (x >= 1280)
        for (u32 t = 0; t < 64; ++t) {
            Vec3 dir = corner - p->pm.origin;
            if (slide) dir = bot_slide_along_walls(*w, *p, dir);
            UserCmd c = stest::cmd(grim::rad_to_deg(grim::det_atan2(dir.y, dir.x)), 0.0f, 127, 0, 0);
            c.command_number = t + 1;
            c.tick = w->tick();
            w->set_player_cmd(slot, c);
            w->run_tick();
            p = w->player(slot);
        }
        return p->pm.origin;
    };
    const Vec3 pushed = walk(false);
    const Vec3 slid = walk(true);
    CAPTURE(pushed);
    CAPTURE(slid);
    CHECK(pushed.y > 1280.0f);  // pressing into the wall: still beside the doorway after a second
    CHECK(slid.y < 1200.0f);    // along it: through the doorway within a second
}

namespace {

// The bots' room with the way round the north end of the middle wall narrowed to a gap one bot
// wide, and a training dummy standing in it: the shortest way to Nexus A is blocked by a
// character that never moves. The way round the south end of the wall is free.
constexpr f32 kGapSouth = 256.0f;  // the middle wall's north end
constexpr f32 kGapNorth = 336.0f;
const Vec3 kGapDummy(0.0f, (kGapSouth + kGapNorth) * 0.5f, 40.0f);

std::vector<u8> blocked_gap_map() {
    stest::MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    b.world_box(Vec3(-btest::kWallHalf, -kGapSouth, 0), Vec3(btest::kWallHalf, kGapSouth, 384));
    b.world_box(Vec3(-btest::kWallHalf, kGapNorth, 0), Vec3(btest::kWallHalf, 1024, 384));
    btest::add_sunder_entities(b);
    const auto kv = stest::MapBuilder::kv;
    b.entity(kv("classname", "info_target_dummy") + kv("origin", stest::MapBuilder::vec(kGapDummy)) +
             kv("angle", "180") + kv("health", "100000"));
    return btest::with_navmesh(b.build("bots_gap_test", 0x6A9));
}

}  // namespace

TEST_CASE("bot routes: a detour leads around a character in a gap, and there is none in the only way") {
    const std::vector<u8> map = blocked_gap_map();
    BotSim sim(btest::short_rules(), false, 7, false, &map);
    const grim::NavMesh& nav = sim.w->nav();
    // West of the gap, against the dummy: the way to Nexus A is round the south end of the wall.
    const Vec3 at_gap(-40.0f, kGapDummy.y, 0.0f);
    Vec3 via;
    REQUIRE(bot_find_detour(nav, at_gap, btest::kNexusA, kGapDummy, &via));
    CHECK(via.y < -kGapSouth);
    // With the south end walled up too, the dummy stands in the only way.
    stest::MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    b.world_box(Vec3(-btest::kWallHalf, -1024, 0), Vec3(btest::kWallHalf, kGapSouth, 384));
    b.world_box(Vec3(-btest::kWallHalf, kGapNorth, 0), Vec3(btest::kWallHalf, 1024, 384));
    btest::add_sunder_entities(b);
    const std::vector<u8> closed = btest::with_navmesh(b.build("bots_closed_test", 0x6AA));
    BotSim only(btest::short_rules(), false, 7, false, &closed);
    CHECK_FALSE(bot_find_detour(only.w->nav(), at_gap, btest::kNexusA, kGapDummy, &via));
}

// Regression: a Warden stood for 10 s behind his team's Skeleton, which guarded the gap between a
// pillar and the wall that his path went through (headless match, seed 1007).
TEST_CASE("bot sunder: a bot walks around a character that blocks a gap on its path") {
    const std::vector<u8> map = blocked_gap_map();
    game::SunderRules rules = btest::short_rules();
    rules.round_time = 115.0f;  // room for a late execute and the way round
    // A round whose plan sends the lone carrier through the gap: the shortest route to A.
    std::unique_ptr<BotSim> sim;
    u32 slot = 0;
    for (u64 seed = 1; seed <= 32 && !sim; ++seed) {
        auto s = std::make_unique<BotSim>(rules, false, seed, false, &map);
        slot = static_cast<u32>(s->add("carrier", kTeamCovenant));
        REQUIRE(s->until(MatchPhase::Live, 64 * 30));
        const BotPlay& play = s->director.plan(kTeamCovenant).play;
        if (play.site == 'A' && play.approach[0].route == 0) sim = std::move(s);
    }
    REQUIRE(sim);
    const BotSite* a = sim->director.annotations().site('A');
    REQUIRE(a);
    REQUIRE(a->route[0].via.y > 0.0f);  // through the gap
    REQUIRE(sim->until(MatchPhase::RiftPlanted, 64 * 110));
    const SunderBot& bot = sim->director.bot(slot);
    CHECK(sim->s().rift_site == 'A');
    CHECK(bot.stats().max_stuck_ticks >= 64);  // it did run into the dummy
    CHECK(bot.stats().stuck_reports == 0);
}

// Regression (headless match, seed 1019): a bot stood behind its own team's Skeleton, which guarded
// the only way on its path. A Skeleton now steps aside for a teammate that walks into it.
TEST_CASE("bot sunder: a bot gets past its own team's Skeleton guarding the only way") {
    // A gap through the middle wall is the only way to either site: 64 u, two characters' width
    // with nothing to spare (the navmesh needs more than 56): no way past a Skeleton standing in it.
    constexpr f32 kNarrowSouth = 260.0f;
    constexpr f32 kNarrowNorth = 324.0f;
    stest::MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    b.world_box(Vec3(-btest::kWallHalf, -1024, 0), Vec3(btest::kWallHalf, kNarrowSouth, 384));
    b.world_box(Vec3(-btest::kWallHalf, kNarrowNorth, 0), Vec3(btest::kWallHalf, 1024, 384));
    btest::add_sunder_entities(b);
    const std::vector<u8> map = btest::with_navmesh(b.build("bots_closed_test", 0x6AA));
    game::SunderRules rules = btest::short_rules();
    rules.round_time = 115.0f;
    BotSim sim(rules, false, 7, false, &map);
    const u32 slot = static_cast<u32>(sim.add("carrier", kTeamCovenant));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    // Two Covenant Skeletons, set to guard for the whole test: one in the gap, one out of the way.
    const ItemSpellDef* bell = sv_spell_world(*sim.w)->spells.item(static_cast<u32>(sim.items.find_id("grave_bell")));
    REQUIRE(bell);
    const u16 item = static_cast<u16>(sim.items.find_id("grave_bell") + 1);
    REQUIRE(sv_minions_summon(*sim.w, sim.w->player_handle(slot), item, bell->cast[0].thrown.summon,
                              Vec3(-1000, -800, 0), Vec3(1, 0, 0)) == 2);
    const Vec3 spots[2] = {Vec3(0.0f, (kNarrowSouth + kNarrowNorth) * 0.5f, 0.0f), Vec3(-1000.0f, -800.0f, 0.0f)};
    u32 k = 0;
    for (u32 i = 0; i < sim.w->entities().high_water(); ++i) {
        MinionComponent* m = sim.w->minions().get(i);
        if (!m) continue;
        m->pm = pmove_spawn_state(spots[k] + Vec3(0, 0, 40));
        sim.w->entities().at(i).origin = m->pm.origin;
        m->state = MinionState::Guard;
        m->goal = spots[k++];
        m->end_tick = sim.w->tick() + 64 * 200;  // no falling apart after 20 s: it must make way
    }
    REQUIRE(k == 2);
    REQUIRE(sim.w->nav().path_length(Vec3(-1000, 300, 0), btest::kNexusA) > 0.0f);  // the gap is on the mesh
    REQUIRE(sim.until(MatchPhase::RiftPlanted, 64 * 100));
    CHECK(sim.director.bot(slot).stats().stuck_reports == 0);
}

TEST_CASE("bot sunder: bots wait at a timed gate without counting as stuck, then go through") {
    // Regression (ashford_mvp): Covenant bots queueing at the closed portcullis counted as stuck,
    // asked the bots in front to step aside and jammed the doorway after it opened.
    const std::vector<u8> map = btest::gated_map();
    BotSim sim(btest::short_rules(), true, 7, false, &map);
    std::vector<u32> cov;
    for (int i = 0; i < 5; ++i) cov.push_back(static_cast<u32>(sim.add("c", kTeamCovenant)));
    REQUIRE(sim.until(MatchPhase::Live, 64 * 30));
    // The gate opens 5 s into the round; 6 s later every bot is through it.
    sim.step(64 * 11);
    for (const u32 slot : cov) {
        CAPTURE(slot);
        const PlayerComponent* p = sim.w->player(slot);
        REQUIRE(p);
        CHECK(p->pm.origin.x > btest::kPartitionX + 48.0f);
        CHECK(sim.director.bot(slot).stats().max_stuck_ticks < 128u);
    }
}

TEST_CASE("bot sunder: after the plant the Covenant guards from the map's post-plant spots") {
    const std::vector<u8> map = btest::gated_map();
    BotSim sim(btest::short_rules(), true, 7, false, &map);
    const u32 carrier = static_cast<u32>(sim.add("c", kTeamCovenant));
    const u32 other = static_cast<u32>(sim.add("c2", kTeamCovenant));
    REQUIRE(sim.until(MatchPhase::RiftPlanted, 64 * 90));
    sim.step(12);  // a decision after the plant
    const BotSite& site = sim.director.annotations().nearest_site(sim.w->entity(sim.s().seed)->origin);
    REQUIRE(site.guard_count == 1);
    for (const u32 slot : {carrier, other}) {
        CAPTURE(slot);
        CHECK(sim.director.bot(slot).goal() == BotGoal::Guard);
        CHECK(grim::length2d(sim.director.bot(slot).goal_pos() - site.guard[0].pos) < 1.0f);
    }
}

namespace {

// The view of a player as the director's sight reads it (the last command's angles).
void face(GameWorld& w, u32 slot, f32 yaw) {
    PlayerComponent* p = w.player(slot);
    REQUIRE(p);
    usercmd_set_angles(p->last_cmd, grim::Angles(0.0f, yaw, 0.0f));
}

bool holds(const GameWorld& w, u32 slot, const char* item) {
    const PlayerComponent* p = w.player(slot);
    return p && p->held_index < p->inventory_count && w.items().at(p->inventory[p->held_index]).name.view() == item;
}

// The bots' room without its walls, with a tomb in the middle: 40 high, so two players on either
// side see each other over it and neither walks across it.
std::vector<u8> tomb_map() {
    stest::MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    b.world_box(Vec3(-48, -160, 0), Vec3(48, 160, 40));
    btest::add_sunder_entities(b);
    return btest::with_navmesh(b.build("bots_tomb_test", 0x70B));
}

}  // namespace

// Regression (headless match, Mirewood Abbey seed 3008): a carrier on its way to plant had the seed
// in its hand when two Wardens came into view; it never drew its wand and stood facing them until
// the round ran out.
TEST_CASE("bot sunder: a carrier with the seed in its hand draws its wand to fight") {
    BotSim sim(btest::short_rules(), false);
    const u32 carrier = static_cast<u32>(sim.add("carrier", kTeamCovenant));
    const i32 added = sim.w->add_player("enemy", kTeamWardens, false);
    REQUIRE(added >= 0);
    const u32 enemy = static_cast<u32>(added);
    REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
    const SunderBot& bot = sim.director.bot(carrier);
    for (u32 t = 0; t < 64 * 40 && bot.goal() != BotGoal::Plant; ++t) sim.step();
    REQUIRE(bot.goal() == BotGoal::Plant);
    REQUIRE(stest::select_item(*sim.w, static_cast<i32>(carrier), "rift_seed"));
    // An enemy 400 units ahead in the open, in view.
    stest::place(*sim.w, carrier, Vec3(-600, 600, 40));
    stest::place(*sim.w, enemy, Vec3(-200, 600, 40));
    face(*sim.w, carrier, 0.0f);
    const u32 casts = bot.stats().casts;
    for (u32 t = 0; t < 64 * 5 && bot.stats().casts == casts; ++t) {
        sim.step();
        REQUIRE(bot.goal() == BotGoal::Plant);  // still the plant's carrier: the fight alone draws the wand
    }
    CHECK(bot.stats().casts > casts);
    CHECK_FALSE(holds(*sim.w, carrier, "rift_seed"));
}

// Regression (the same match): two Wardens left with their daggers ran straight at the carrier and
// pushed against a tomb between them for the rest of the round.
TEST_CASE("bot sunder: a bot left with its dagger walks round what stands between it and its target") {
    const std::vector<u8> map = tomb_map();
    BotSim sim(btest::short_rules(), false, 7, false, &map);
    const u32 warden = static_cast<u32>(sim.add("warden", kTeamWardens));
    const i32 added = sim.w->add_player("enemy", kTeamCovenant, false);
    REQUIRE(added >= 0);
    const u32 enemy = static_cast<u32>(added);
    REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
    PlayerComponent* p = sim.w->player(warden);
    for (u32 i = 0; i < p->inventory_count; ++i) p->spell.charges[i] = p->spell.reserve[i] = 0;  // the wand is spent
    // Either side of the tomb, the Warden looking across it.
    stest::place(*sim.w, warden, Vec3(300, 0, 40));
    stest::place(*sim.w, enemy, Vec3(-300, 0, 40));
    face(*sim.w, warden, 180.0f);
    const PlayerComponent* q = sim.w->player(enemy);
    const f32 health = q->health;
    for (u32 t = 0; t < 64 * 12 && q->alive && q->health == health; ++t) sim.step();
    CHECK((!q->alive || q->health < health));  // it got there and struck
    CHECK(sim.director.bot(warden).stats().stuck_reports == 0);
}

// Regression (headless matches, Emberforge and Ashford Keep): a bot drew its Chain Lightning Tome with
// the trigger down. A channel starts only on a new press, so it held the trigger, facing an enemy
// with full fuel, for up to six seconds, until its aim happened to leave the target.
TEST_CASE("bot sunder: a bot whose trigger is down when it draws a channelled item presses it again") {
    BotSim sim(btest::short_rules(), false);
    const u32 slot = static_cast<u32>(sim.add("storm", kTeamCovenant));
    const i32 added = sim.w->add_player("enemy", kTeamWardens, false);
    REQUIRE(added >= 0);
    REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
    PlayerComponent* p = sim.w->player(slot);
    REQUIRE(p->inventory_count < kMaxInventory);
    const u32 tome = p->inventory_count++;
    p->inventory[tome] = static_cast<u16>(sim.items.find_id("chain_lightning_tome"));
    p->spell.charges[tome] = 64;
    p->spell.reserve[tome] = 128;
    REQUIRE(stest::select_item(*sim.w, static_cast<i32>(slot), "chain_lightning_tome"));
    // Close enough that the bot's aim never leaves the enemy; the tome cannot cast for two seconds.
    stest::place(*sim.w, slot, Vec3(-600, 600, 40));
    stest::place(*sim.w, static_cast<u32>(added), Vec3(-520, 600, 40));
    face(*sim.w, slot, 0.0f);
    p->spell.next_cast_tick = (sim.w->tick() + 64 * 2) * kSubTicks;
    sim.step(64);
    const PlayerComponent* q = sim.w->player(static_cast<u32>(added));
    const f32 health = q->health;
    // Now as after the draw: the trigger down, no channel running, the tome ready for some time.
    p->spell.flags = static_cast<u8>(p->spell.flags | kSpellFlagPrimaryDown);
    p->spell.next_cast_tick = (sim.w->tick() - 8) * kSubTicks;
    for (u32 t = 0; t < 32 && q->alive && q->health == health; ++t) sim.step();
    CHECK((!q->alive || q->health < health));  // it cast within half a second
}
