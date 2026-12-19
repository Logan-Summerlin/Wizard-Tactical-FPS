// Minions (MVP M8; docs/design/minions.md): the Grave Bell's skeletons on a
// map with a baked navmesh: the definitions, rising, advancing along the
// throw, engaging an enemy in sight, the telegraphed swing (and
// backpedalling out of it), stepping aside for a teammate who walks into one,
// headshots, the caps, the lifetime, sight through fog, and in Sunder the
// rewards and the collapse at the round's end.
#include <doctest.h>

#include "bot_test_util.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_combat.h"
#include "game/server/sv_minions.h"
#include "game/shared/spell_cast.h"

using namespace game;
using btest::Vec3;

namespace {

// A sandbox world on the bots' test map (a navmesh) with the game's items.
struct World {
    stest::SpellsOn on;
    std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    ItemTable items;
    std::unique_ptr<GameWorld> w;
    u32 command = 0;

    // `nav`: the test map with its navmesh (else the map alone: minions walk straight).
    explicit World(bool nav = true) {
        sv_minions_init();
        REQUIRE(items.load_gdf(defs, "items.gdf").ok());
        sv_spells_set_definitions_override(defs);
        GameWorldConfig cfg;
        cfg.items = &items;
        w = stest::make_world(nav ? btest::build_map(false) : btest::build_map_bytes(false, std::string()), cfg,
                              "bots_test");
        REQUIRE(w->nav().loaded() == nav);
    }
    ~World() {
        w.reset();
        sv_spells_set_definitions_override({});
        sv_minions_shutdown();
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    u32 add(const char* name, u8 team, Vec3 at) {
        const i32 slot = w->add_player(name, team, false);
        REQUIRE(slot >= 0);
        stest::place(*w, static_cast<u32>(slot), at);
        return static_cast<u32>(slot);
    }
    const SummonDef& bell() const {
        const ItemSpellDef* d = sv_spell_world(*w)->spells.item(static_cast<u32>(items.find_id("grave_bell")));
        REQUIRE(d);
        return d->cast[0].thrown.summon;
    }
    u16 bell_item() const { return static_cast<u16>(items.find_id("grave_bell") + 1); }
    u32 summon(u32 owner, Vec3 at, Vec3 dir) {
        return sv_minions_summon(*w, w->player_handle(owner), bell_item(), bell(), at, dir);
    }
    void run(u32 ticks = 1) { run_with(kMaxPlayers, UserCmd{}, ticks); }
    // Runs `ticks` with player `mover` sending `move` (every other player stands).
    void run_with(u32 mover, UserCmd move, u32 ticks) {
        for (u32 t = 0; t < ticks; ++t) {
            for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
                if (!w->player(slot)) continue;
                UserCmd c = slot == mover ? move : UserCmd{};
                c.command_number = ++command;
                c.tick = w->tick();
                w->set_player_cmd(slot, c);
            }
            w->run_tick();
        }
    }
    u32 alive(u8 team = kTeamCount) const {
        u32 n = 0;
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const MinionComponent* m = w->minions().get(i);
            if (m && !m->dead && (team == kTeamCount || w->entities().at(i).team == team)) ++n;
        }
        return n;
    }
    // The k-th minion (index order), nullptr past the end.
    const MinionComponent* minion(u32 k, EntityHandle* h = nullptr) const {
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            if (!w->minions().has(i)) continue;
            if (k-- == 0) {
                if (h) *h = w->entities().handle_of(i);
                return w->minions().get(i);
            }
        }
        return nullptr;
    }
};

}  // namespace

TEST_CASE("minions: the skeleton of items.gdf equals the built-in one") {
    MinionTable file;
    REQUIRE(file.load(grim_test::read_source_text("content/defs/items.gdf"), "items.gdf").ok());
    MinionTable builtin;
    builtin.load_builtin();
    REQUIRE(file.find_id("skeleton") >= 0);
    REQUIRE(builtin.find_id("skeleton") >= 0);
    const MinionDef& a = file.at(static_cast<u32>(file.find_id("skeleton")));
    const MinionDef& b = builtin.at(static_cast<u32>(builtin.find_id("skeleton")));
    CHECK(a.health == 60.0f);
    CHECK(a.move_speed == 230.0f);
    CHECK(a.damage == 20.0f);
    CHECK(a.windup == 0.4f);
    CHECK(a.sight_range == 600.0f);
    CHECK(a.cap_per_team == 4);
    CHECK(a.kill_reward == 50);
    for (const auto& [x, y] : {std::pair{a.health, b.health},
                               {a.move_speed, b.move_speed},
                               {a.damage, b.damage},
                               {a.attack_interval, b.attack_interval},
                               {a.attack_range, b.attack_range},
                               {a.sight_range, b.sight_range},
                               {a.windup, b.windup},
                               {a.rise_time, b.rise_time},
                               {a.think_rate, b.think_rate}}) {
        CHECK(x == y);
    }
    CHECK(a.cap_per_team == b.cap_per_team);
    CHECK(a.kill_reward == b.kill_reward);
    CHECK(a.model.view() == b.model.view());
}

TEST_CASE("minions: a Grave Bell raises two skeletons that rise, advance along the throw, then guard") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    REQUIRE(t.summon(owner, Vec3(-1000, 600, 0), Vec3(1, 0, 0)) == 2);
    CHECK(t.alive(kTeamCovenant) == 2);
    EntityHandle h;
    const MinionComponent* m = t.minion(0, &h);
    REQUIRE(m);
    CHECK(m->state == MinionState::Rise);
    CHECK(m->health == 60.0f);
    const Vec3 start = m->pm.origin;
    t.run(64);  // the 1 s rise
    CHECK(grim::length2d(t.minion(0)->pm.origin - start) < 8.0f);
    t.run(64 * 3);
    CHECK(t.minion(0)->state == MinionState::Advance);
    CHECK(t.minion(0)->pm.origin.x > start.x + 400.0f);  // 230 u/s along +x
    t.run(64 * 6);
    m = t.minion(0);
    CHECK(m->state == MinionState::Guard);
    CHECK(m->pm.origin.x > start.x + 1300.0f);
    CHECK(m->pm.origin.x < start.x + 1600.0f);
    // Both are solid characters the world collides with and traces.
    CharacterHitbox boxes[kMaxCharacterHitboxes];
    CHECK(t.w->character_hitboxes(h, boxes) > 0);
}

TEST_CASE("minions: on a map without a navmesh they walk straight along the throw until a wall") {
    World t(false);
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    // From x -1000 toward the middle wall (x -64..64, y -256..256): the path at y 0 meets it ...
    REQUIRE(t.summon(owner, Vec3(-1000, 0, 0), Vec3(1, 0, 0)) == 2);
    const Vec3 start = t.minion(0)->pm.origin;
    t.run(64 * 7);
    const MinionComponent* m = t.minion(0);
    CHECK(m->state == MinionState::Guard);
    CHECK(m->pm.origin.x > start.x + 800.0f);
    CHECK(m->pm.origin.x < -64.0f);  // stopped at the wall
    // ... at y 600 nothing is in the way: the full 1,500 u.
    World u(false);
    const u32 o2 = u.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    REQUIRE(u.summon(o2, Vec3(-1000, 600, 0), Vec3(1, 0, 0)) == 2);
    const Vec3 s2 = u.minion(0)->pm.origin;
    u.run(64 * 9);
    CHECK(u.minion(0)->pm.origin.x > s2.x + 1300.0f);
}

TEST_CASE("minions: they engage an enemy in sight, swing after a 0.4 s wind-up; backpedalling dodges it") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(-650, 600, 40));
    REQUIRE(t.summon(owner, Vec3(-1000, 600, 0), Vec3(1, 0, 0)) == 2);
    // Rise, then walk at the enemy until a swing starts.
    u32 swing_start = 0;
    for (u32 i = 0; i < 64 * 4 && !swing_start; ++i) {
        t.run();
        for (u32 k = 0; k < 2; ++k) {
            if (t.minion(k)->swing_tick) swing_start = t.w->tick();
        }
    }
    REQUIRE(swing_start);
    CHECK(t.minion(0)->state == MinionState::Engage);
    CHECK(t.minion(0)->target == t.w->player_handle(enemy));
    // The wind-up: no damage before it lands (0.4 s = 26 ticks), then 20.
    t.run(20);
    CHECK(t.w->player(enemy)->health == 100.0f);
    t.run(10);
    CHECK(t.w->player(enemy)->health <= 80.0f);
    CHECK(t.w->player(enemy)->last_attacker == t.w->player_handle(owner));

    SUBCASE("backpedalling") {
        // The next swing: the enemy steps far away during its wind-up.
        for (u32 i = 0; i < 64 * 2; ++i) {
            t.run();
            if (t.minion(0)->swing_tick || t.minion(1)->swing_tick) break;
        }
        const f32 hp = t.w->player(enemy)->health;
        stest::place(*t.w, enemy, Vec3(-650, 950, 40));
        t.run(30);
        CHECK(t.w->player(enemy)->health == hp);
    }
}

// Headless matches (seed 1019): a Covenant bot fetching the dropped seed stood 10 s behind its own
// team's Skeleton, which guarded the only way to it.
TEST_CASE("minions: a teammate walking into a guarding skeleton makes it step aside; one standing by does not") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    REQUIRE(t.summon(owner, Vec3(-1000, 600, 0), Vec3(1, 0, 0)) == 2);
    t.run(64 * 10);
    REQUIRE(t.minion(0)->state == MinionState::Guard);
    const Vec3 spot = t.minion(0)->pm.origin;
    const u32 mate = t.add("mate", kTeamCovenant, spot - Vec3(40, 0, 0));
    SUBCASE("standing by") {
        t.run(64 * 2);
        CHECK(grim::length2d(t.minion(0)->pm.origin - spot) < 4.0f);
    }
    SUBCASE("walking into it") {
        // East, straight at it: within a second it steps aside (the teammate's right: south).
        t.run_with(mate, stest::cmd(0.0f, 0.0f, kMoveAxisMax), 64);
        const MinionComponent* m = t.minion(0);
        CHECK(grim::length2d(m->pm.origin - spot) > 32.0f);
        CHECK(m->pm.origin.y < spot.y - 24.0f);
        CHECK(m->state == MinionState::Guard);
        // It guards where it stepped to: back on its spot it would block the way again.
        t.run(64 * 3);
        CHECK(t.minion(0)->state == MinionState::Guard);
        CHECK(grim::length2d(t.minion(0)->goal - spot) > 32.0f);
        CHECK(grim::length2d(t.minion(0)->pm.origin - t.minion(0)->goal) < 64.0f);
    }
}

TEST_CASE("minions: any headshot kills; body hits wear them down") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(1700, 600, 40));
    REQUIRE(t.summon(owner, Vec3(-1000, 600, 0), Vec3(1, 0, 0)) == 2);
    EntityHandle a, b;
    t.minion(0, &a);
    t.minion(1, &b);
    DamageInfo hit;
    hit.attacker = t.w->player_handle(enemy);
    hit.amount = 5.0f;
    hit.hit_group = kHitHead;
    t.w->apply_damage(a, hit);
    CHECK(t.w->minions().get(a.index())->dead);
    hit.hit_group = kHitChest;
    hit.amount = 30.0f;
    t.w->apply_damage(b, hit);
    CHECK(t.w->minions().get(b.index())->health == 30.0f);
    t.w->apply_damage(b, hit);
    CHECK(t.w->minions().get(b.index())->dead);
    // The corpses are removed.
    t.run(64 * 2);
    CHECK_FALSE(t.w->entity(a));
    CHECK_FALSE(t.w->entity(b));
}

TEST_CASE("minions: at most 4 per team and 10 in all (the oldest collapses); they last 20 s") {
    World t;
    const u32 cov = t.add("cov", kTeamCovenant, Vec3(-1700, 600, 40));
    const u32 war = t.add("war", kTeamWardens, Vec3(1700, -600, 40));
    t.summon(cov, Vec3(-1000, 600, 0), Vec3(1, 0, 0));
    t.run();
    t.summon(cov, Vec3(-1000, 300, 0), Vec3(1, 0, 0));
    t.run();
    t.summon(cov, Vec3(-1000, -600, 0), Vec3(1, 0, 0));
    CHECK(t.alive(kTeamCovenant) == 4);
    // The first two (the oldest) collapsed.
    CHECK(t.minion(0)->dead);
    CHECK(t.minion(1)->dead);
    for (int i = 0; i < 4; ++i) {
        t.run();
        t.summon(war, Vec3(1000.0f, -600.0f + 200.0f * static_cast<f32>(i), 0.0f), Vec3(-1, 0, 0));
    }
    CHECK(t.alive(kTeamWardens) == 4);
    CHECK(t.alive() <= kMaxMinionsAlive);
    t.run(seconds_to_ticks(20.0f) + 4);
    CHECK(t.alive() == 0);
}

TEST_CASE("minions: fog hides an enemy from them") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(-500, 600, 40));
    // They walk away (west) along y 600: the cloud between them and the enemy hides it all along.
    REQUIRE(t.summon(owner, Vec3(-1000, 600, 0), Vec3(-1, 0, 0)) == 2);
    const ItemSpellDef* fog = sv_spell_world(*t.w)->spells.item(static_cast<u32>(t.items.find_id("fog_scroll")));
    REQUIRE(fog);
    combat_go_off(*sv_spell_world(*t.w), t.w->player_handle(enemy), kNullEntity, *fog, Vec3(-750, 600, 0),
                  Vec3(0, 0, 1));
    for (u32 i = 0; i < 64 * 3; ++i) {
        t.run();
        REQUIRE(t.minion(0)->state != MinionState::Engage);
        REQUIRE(t.minion(1)->state != MinionState::Engage);
    }
    // Without the fog, the same start engages.
    World u;
    const u32 owner2 = u.add("owner", kTeamCovenant, Vec3(-1700, 600, 40));
    u.add("enemy", kTeamWardens, Vec3(-500, 600, 40));
    REQUIRE(u.summon(owner2, Vec3(-1000, 600, 0), Vec3(-1, 0, 0)) == 2);
    u.run(64 * 2);
    CHECK(u.minion(0)->state == MinionState::Engage);
}

TEST_CASE(
    "minions: in Sunder an enemy minion pays 50, a minion's kill pays its owner, the round's end collapses them") {
    btest::BotSim sim;
    sv_minions_init();
    const i32 cov = sim.w->add_player("cov", kTeamCovenant, false);
    const i32 war = sim.w->add_player("war", kTeamWardens, false);
    REQUIRE(cov >= 0);
    REQUIRE(war >= 0);
    REQUIRE(sim.until(MatchPhase::Live, 64 * 10));
    const ItemSpellDef* bell = sv_spell_world(*sim.w)->spells.item(static_cast<u32>(sim.items.find_id("grave_bell")));
    REQUIRE(bell);
    const u16 item = static_cast<u16>(sim.items.find_id("grave_bell") + 1);
    REQUIRE(sv_minions_summon(*sim.w, sim.w->player_handle(static_cast<u32>(cov)), item, bell->cast[0].thrown.summon,
                              Vec3(0, 600, 0), Vec3(1, 0, 0)) == 2);
    EntityHandle m;
    for (u32 i = 0; i < sim.w->entities().high_water() && !m; ++i) {
        if (sim.w->minions().has(i)) m = sim.w->entities().handle_of(i);
    }
    REQUIRE(m);
    const u32 gold = sim.w->player(static_cast<u32>(war))->gold;
    DamageInfo hit;
    hit.attacker = sim.w->player_handle(static_cast<u32>(war));
    hit.amount = 100.0f;
    sim.w->apply_damage(m, hit);
    CHECK(sim.w->player(static_cast<u32>(war))->gold == gold + 50);
    // A kill by the other minion is the owner's, with the Grave Bell's reward (300).
    const u32 cov_gold = sim.w->player(static_cast<u32>(cov))->gold;
    DamageInfo swing;
    swing.attacker = sim.w->player_handle(static_cast<u32>(cov));
    swing.amount = 1000.0f;
    swing.item = item;
    sim.w->apply_damage(sim.w->player_handle(static_cast<u32>(war)), swing);
    CHECK(sim.w->player(static_cast<u32>(cov))->gold == cov_gold + 300);
    // The round ends (the last Warden died): the minions collapse.
    sim.step(4);
    u32 alive = 0;
    for (u32 i = 0; i < sim.w->entities().high_water(); ++i) {
        const MinionComponent* mc = sim.w->minions().get(i);
        alive += mc && !mc->dead ? 1u : 0u;
    }
    CHECK(alive == 0);
    sv_minions_shutdown();
}
