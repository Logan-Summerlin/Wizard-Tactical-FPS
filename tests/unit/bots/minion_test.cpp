// Minions: the Grave Bell's Skeletons: the definitions, rising and advancing along the throw, engaging an enemy in
// sight, the telegraphed swing, stepping aside for a teammate, headshots, the caps, the lifetime, sight through fog,
// and in Sunder the rewards and the collapse at the round's end.
#include <doctest.h>

#include "bot_test_util.h"

using namespace game;
using btest::Vec3;

namespace {

// A sandbox on the bots' map with its navmesh, or (`nav` false) without one: minions walk straight.
struct World : stest::Sim {
    explicit World(bool nav = true)
        : Sim(nav ? btest::with_navmesh(btest::bots_map().build()) : btest::bots_map().build()) {
        REQUIRE(w->nav().loaded() == nav);
    }
    u32 summon(u32 owner, Vec3 at, Vec3 dir = Vec3(1, 0, 0)) {
        return sv_minions_summon(*w, handle(owner), static_cast<u16>(id("grave_bell") + 1),
                                 def("grave_bell").cast[0].thrown.summon, at, dir);
    }
    u32 alive(u8 team) const {
        u32 n = 0;
        for (u32 k = 0; k < w->minions().size(); ++k) {
            const u32 i = w->minions().dense_entity(k);
            n += !w->minions().get(i)->dead && w->entities().at(i).team == team ? 1u : 0u;
        }
        return n;
    }
    // The k-th minion in entity order.
    const MinionComponent& minion(u32 k, EntityHandle* h = nullptr) const {
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            if (!w->minions().has(i) || k-- != 0) continue;
            if (h) *h = w->entities().handle_of(i);
            return *w->minions().get(i);
        }
        FAIL("no such minion");
        return *w->minions().get(0);
    }
};

const Vec3 kOwnerAt(-1700, 600, 40);
const Vec3 kBellAt(-1000, 600, 0);

}  // namespace

TEST_CASE("minions: the skeleton of items.gdf equals the built-in one") {
    MinionTable file, builtin;
    REQUIRE(file.load(grim_test::read_source_text("content/defs/items.gdf"), "items.gdf").ok());
    builtin.load_builtin();
    REQUIRE(file.find_id("skeleton") >= 0);
    REQUIRE(builtin.find_id("skeleton") >= 0);
    const MinionDef& a = file.at(static_cast<u32>(file.find_id("skeleton")));
    const MinionDef& b = builtin.at(static_cast<u32>(builtin.find_id("skeleton")));
    CHECK(a.health == 60.0f);
    CHECK(a.damage == 20.0f);
    CHECK(a.windup == 0.4f);
    for (const f32 MinionDef::*field : {&MinionDef::health, &MinionDef::move_speed, &MinionDef::damage,
                                        &MinionDef::attack_interval, &MinionDef::attack_range, &MinionDef::sight_range,
                                        &MinionDef::windup, &MinionDef::rise_time, &MinionDef::think_rate}) {
        CHECK(a.*field == b.*field);
    }
    CHECK(a.cap_per_team == b.cap_per_team);
    CHECK(a.kill_reward == b.kill_reward);
    CHECK(a.model.view() == b.model.view());
}

TEST_CASE("minions: a Grave Bell raises two skeletons that rise, advance along the throw, then guard") {
    World t;
    const u32 owner = t.add("owner", kOwnerAt, kTeamCovenant);
    REQUIRE(t.summon(owner, kBellAt) == 2);
    CHECK(t.alive(kTeamCovenant) == 2);
    EntityHandle h;
    const MinionComponent& m = t.minion(0, &h);
    CHECK(m.state == MinionState::Rise);
    const Vec3 start = m.pm.origin;
    t.run(64);  // the rise
    CHECK(grim::length2d(m.pm.origin - start) < 8.0f);
    t.run(64 * 3);
    CHECK(m.state == MinionState::Advance);
    CHECK(m.pm.origin.x > start.x + 400.0f);
    t.run(64 * 6);
    CHECK(m.state == MinionState::Guard);
    CHECK(m.pm.origin.x > start.x + 1300.0f);
    CHECK(m.pm.origin.x < start.x + 1600.0f);
    CharacterHitbox boxes[kMaxCharacterHitboxes];
    CHECK(t.w->character_hitboxes(h, boxes) > 0);
}

TEST_CASE("minions: on a map without a navmesh they walk straight along the throw until a wall") {
    // Toward the middle wall (x -64..64) at y 0, past it at y 600.
    for (const f32 y : {0.0f, 600.0f}) {
        CAPTURE(y);
        World t(false);
        const u32 owner = t.add("owner", kOwnerAt, kTeamCovenant);
        REQUIRE(t.summon(owner, Vec3(-1000, y, 0)) == 2);
        const f32 start = t.minion(0).pm.origin.x;
        t.run(64 * 9);
        CHECK(t.minion(0).state == MinionState::Guard);
        CHECK(t.minion(0).pm.origin.x > start + (y == 0.0f ? 800.0f : 1300.0f));
        if (y == 0.0f) CHECK(t.minion(0).pm.origin.x < -64.0f);
    }
}

TEST_CASE("minions: they engage an enemy in sight, swing after a 0.4 s wind-up; backpedalling dodges it") {
    World t;
    const u32 owner = t.add("owner", kOwnerAt, kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-650, 600, 40), kTeamWardens);
    REQUIRE(t.summon(owner, kBellAt) == 2);
    const auto wait_for_swing = [&] {
        for (u32 i = 0; i < 64 * 4 && !t.minion(0).swing_tick && !t.minion(1).swing_tick; ++i) t.run();
        REQUIRE((t.minion(0).swing_tick || t.minion(1).swing_tick));
    };
    wait_for_swing();
    CHECK(t.minion(0).state == MinionState::Engage);
    CHECK(t.minion(0).target == t.handle(enemy));
    t.run(20);  // it lands after 26 ticks
    CHECK(t.health(enemy) == 100.0f);
    t.run(10);
    CHECK(t.health(enemy) <= 80.0f);
    CHECK(t.p(enemy).last_attacker == t.handle(owner));
    // Out of reach during the next wind-up.
    wait_for_swing();
    const f32 health = t.health(enemy);
    stest::place(*t.w, enemy, Vec3(-650, 950, 40));
    t.run(30);
    CHECK(t.health(enemy) == health);
}

TEST_CASE("minions: a teammate walking into a guarding skeleton makes it step aside; one standing by does not") {
    World t;
    const u32 owner = t.add("owner", kOwnerAt, kTeamCovenant);
    REQUIRE(t.summon(owner, kBellAt) == 2);
    t.run(64 * 10);
    const MinionComponent& m = t.minion(0);
    REQUIRE(m.state == MinionState::Guard);
    const Vec3 spot = m.pm.origin;
    const u32 mate = t.add("mate", spot - Vec3(40, 0, 0), kTeamCovenant);
    t.run(64 * 2);
    CHECK(grim::length2d(m.pm.origin - spot) < 4.0f);
    t.cmds[mate] = stest::cmd(0.0f, 0.0f, kMoveAxisMax);  // east, straight at it
    t.run(64);
    CHECK(m.pm.origin.y < spot.y - 24.0f);  // to the teammate's right
    CHECK(grim::length2d(m.pm.origin - spot) > 32.0f);
    // It guards where it stepped to: back on its spot it would block the way again.
    t.cmds[mate] = UserCmd();
    t.run(64 * 3);
    CHECK(m.state == MinionState::Guard);
    CHECK(grim::length2d(m.goal - spot) > 32.0f);
    CHECK(grim::length2d(m.pm.origin - m.goal) < 64.0f);
}

TEST_CASE("minions: any headshot kills; body hits wear them down") {
    World t;
    const u32 owner = t.add("owner", kOwnerAt, kTeamCovenant);
    REQUIRE(t.summon(owner, kBellAt) == 2);
    EntityHandle a, b;
    const MinionComponent& first = t.minion(0, &a);
    const MinionComponent& second = t.minion(1, &b);
    DamageInfo head;
    head.amount = 5.0f;
    head.hit_group = kHitHead;
    t.w->apply_damage(a, head);
    CHECK(first.dead);
    t.damage(b, 30.0f);
    CHECK(second.health == 30.0f);
    t.damage(b, 30.0f);
    CHECK(second.dead);
    t.run(64 * 2);  // the corpses are removed
    CHECK_FALSE(t.w->entity(a));
    CHECK_FALSE(t.w->entity(b));
}

TEST_CASE("minions: at most 4 per team (the oldest collapses); they last 20 s") {
    World t;
    const u32 cov = t.add("cov", kOwnerAt, kTeamCovenant);
    const u32 war = t.add("war", Vec3(1700, -600, 40), kTeamWardens);
    for (int i = 0; i < 3; ++i) {
        t.summon(cov, Vec3(-1000, 600.0f - 500.0f * static_cast<f32>(i), 0));
        t.summon(war, Vec3(1000, -600.0f + 400.0f * static_cast<f32>(i), 0), Vec3(-1, 0, 0));
        t.run();
    }
    CHECK(t.alive(kTeamCovenant) == 4);
    CHECK(t.alive(kTeamWardens) == 4);
    for (u32 k = 0; k < 4; ++k) CHECK(t.minion(k).dead);  // the first of each team
    t.run(seconds_to_ticks(20.0f) + 4);
    CHECK(t.alive(kTeamCovenant) + t.alive(kTeamWardens) == 0);
}

TEST_CASE("minions: fog hides an enemy from them") {
    for (const bool fog : {true, false}) {
        CAPTURE(fog);
        World t;
        const u32 owner = t.add("owner", kOwnerAt, kTeamCovenant);
        t.add("enemy", Vec3(-500, 600, 40), kTeamWardens);
        // They walk away to the west, the cloud between them and the enemy all along.
        REQUIRE(t.summon(owner, kBellAt, Vec3(-1, 0, 0)) == 2);
        if (fog) t.go_off("fog_scroll", Vec3(-750, 600, 0));
        bool engaged = false;
        for (u32 i = 0; i < 64 * 3; ++i) {
            t.run();
            engaged |= t.minion(0).state == MinionState::Engage || t.minion(1).state == MinionState::Engage;
        }
        CHECK(engaged == !fog);
    }
}

TEST_CASE("minions: in Sunder a minion pays 50, its kill pays its owner, the round's end collapses them") {
    btest::BotSim t;
    const u32 cov = t.add_human(kTeamCovenant), war = t.add_human(kTeamWardens);
    t.until(MatchPhase::Live);
    t.summon(cov, Vec3(0, 600, 0));
    const u32 gold = t.p(war).gold;
    t.damage(t.w->entities().handle_of(t.w->minions().dense_entity(0)), 100.0f, t.handle(war));
    CHECK(t.p(war).gold == gold + 50);
    // A kill by the other minion is the owner's, with the Grave Bell's reward.
    const u32 owner_gold = t.p(cov).gold;
    DamageInfo swing;
    swing.attacker = t.handle(cov);
    swing.amount = 1000.0f;
    swing.item = static_cast<u16>(t.id("grave_bell") + 1);
    t.w->apply_damage(t.handle(war), swing);
    CHECK(t.p(cov).gold == owner_gold + 300);
    CHECK(t.minions_alive() == 1);
    t.step(4);  // the last Warden died
    CHECK(t.minions_alive() == 0);
}
