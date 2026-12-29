// Archetypes: the definitions and their built-in copy, picks and the team limit, a signature charge a life, the
// passives, the Arcane Barrier and the Hex Mark.
#include <doctest.h>

#include "spell_test_util.h"

using namespace game;
using stest::MapBuilder;
using stest::Vec3;

namespace {

GameWorldConfig config(u32 limit) {
    GameWorldConfig cfg;
    cfg.rules.archetypes = limit ? 1 : 0;
    cfg.rules.archetype_limit = limit;
    cfg.rules.cheats = 1;
    return cfg;
}

std::vector<u8> open_room() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.spawn(Vec3(-800, 0, 40));
    return b.build();
}

// `limit`: archetypes of one kind a team may have (0: archetypes off).
struct World : stest::Sim {
    explicit World(u32 limit = 2) : Sim(open_room(), config(limit)) {}

    static u16 arg(const char* archetype) { return static_cast<u16>(sv_archetype_find(archetype) + 1); }
    u32 add(const char* name, u8 team, Vec3 at, const char* archetype = nullptr) {
        const u32 s = Sim::add(name, at, team);
        if (archetype) REQUIRE(w->player_action(s, PlayerAction::Archetype, arg(archetype)));
        return s;
    }
    // Presses and lets go of the signature key.
    void signature(u32 slot) {
        tap(slot, kButtonSpell);
        refused = signature_event(kSignatureEvRefused);
        run();
        refused |= signature_event(kSignatureEvRefused);
    }
    bool refused = false;  // the last signature() was

    EntityHandle barrier() const {
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            if (w->barriers().has(i) && w->entities().live(i)) return w->entities().handle_of(i);
        }
        return kNullEntity;
    }
    bool signature_event(i32 result) const {
        for (u32 n = 0; const GameEvent* e = event(kSpellEvSignature, n); ++n) {
            if (e->iparam == result) return true;
        }
        return false;
    }
};

}  // namespace

TEST_CASE("archetypes: the file parses without warnings; two are playable") {
    ArchetypeTable file;
    REQUIRE(file.load_gdf(grim_test::read_source_text("content/defs/archetypes.gdf"), "archetypes.gdf").ok());
    CHECK(file.warnings() == 0);
    CHECK(file.count() == 6);
    CHECK(file.playable_count() == 2);
    CHECK(file.limit_per_team() == 3);
    const i32 wizard = file.find_id("wizard");
    const i32 warlock = file.find_id("warlock");
    REQUIRE(wizard >= 0);
    REQUIRE(warlock >= 0);
    CHECK(file.at(static_cast<u32>(wizard)).passive.recharge_time_mult == 0.85f);
    CHECK(file.at(static_cast<u32>(warlock)).passive.heal_on_kill == 15.0f);
    const SignatureDef* wall = file.signature_of(wizard);
    REQUIRE(wall);
    CHECK(wall->delivery == SignatureDelivery::Barrier);
    CHECK(wall->size == Vec3(256.0f, 128.0f, 16.0f));
    CHECK(wall->health == 600.0f);
    CHECK(wall->duration == 10.0f);
    const SignatureDef* hex = file.signature_of(warlock);
    REQUIRE(hex);
    CHECK(hex->delivery == SignatureDelivery::Projectile);
    CHECK(hex->speed == 3000.0f);
    CHECK(hex->status == kStatusMarked);
    CHECK(hex->max_charges == 2);
    CHECK(hex->refund_on_kill);
}

TEST_CASE("archetypes: off, nobody gets one") {
    World t(0);
    const u32 classic = t.add("classic", kTeamCovenant, Vec3(-600, 0, 40));
    CHECK(t.p(classic).archetype == 0);
    CHECK(t.p(classic).signature_charges == 0);
    CHECK(t.w->config_strings().get(kCsArchetypes).empty());
}

TEST_CASE("archetypes: a pick over the team's limit is refused; the picks are in the config strings") {
    World t(1);
    const u32 a = t.add("a", kTeamCovenant, Vec3(-600, -200, 40), "wizard");
    const u32 b = t.add("b", kTeamCovenant, Vec3(-600, 0, 40));
    const u32 c = t.add("c", kTeamCovenant, Vec3(-600, 200, 40));
    CHECK(t.p(a).archetype == World::arg("wizard"));
    CHECK(t.p(b).archetype == World::arg("warlock"));  // a random one that the limit allows
    CHECK(t.p(c).archetype == 0);                      // none is left
    t.w->player_action(b, PlayerAction::Archetype, World::arg("wizard"));
    CHECK(t.signature_event(kSignatureEvPickRefused));
    CHECK(t.p(b).archetype == World::arg("warlock"));
    const u32 d = t.add("d", kTeamWardens, Vec3(600, 0, 40), "wizard");  // the other team has its own limit
    CHECK(t.p(d).archetype == World::arg("wizard"));
    t.run();
    const std::string_view cs = t.w->config_strings().get(kCsArchetypes);
    REQUIRE(cs.size() == kMaxPlayers * 2);
    CHECK(cs[a * 2] == static_cast<char>('0' + World::arg("wizard")));
    CHECK(cs[a * 2 + 1] == '1');
    CHECK(cs[c * 2] == '0');
}

TEST_CASE("archetypes: one signature charge per life; casts need a charge") {
    World t;
    const u32 lock = t.add("warlock", kTeamCovenant, Vec3(-600, 0, 40), "warlock");
    CHECK(t.p(lock).signature_charges == 1);
    t.signature(lock);
    CHECK(t.p(lock).signature_charges == 0);
    CHECK_FALSE(t.refused);
    t.signature(lock);
    CHECK(t.refused);
    CHECK(t.p(lock).signature_charges == 0);
    REQUIRE(t.w->kill_player(lock));
    t.run(64 * 4);
    REQUIRE(t.p(lock).alive);
    CHECK(t.p(lock).signature_charges == 1);
}

TEST_CASE("archetypes: Studious recharges 15% faster; Soul Siphon heals 15 on a kill, to 100 at most") {
    World t;
    const u32 wiz = t.add("wizard", kTeamCovenant, Vec3(-600, -200, 40), "wizard");
    const u32 lock = t.add("warlock", kTeamCovenant, Vec3(-600, 200, 40), "warlock");
    for (const u32 s : {wiz, lock}) {
        t.give(s, "stormcaller_staff");
        t.press(s, Vec3(-1024, 0, 64));  // one bolt into the wall
        t.run(40);
        t.tap(s, kButtonRecharge);
        const u32 ticks = t.p(s).spell.recharge_end_tick - (t.w->tick() - 1u);
        CHECK(ticks == seconds_to_ticks(s == wiz ? 2.5f * 0.85f : 2.5f));
    }
    for (const f32 health : {50.0f, 95.0f}) {
        const u32 enemy = t.add("enemy", kTeamWardens, Vec3(600, 0, 40), "wizard");
        t.p(lock).health = health;
        t.damage(t.handle(enemy), 1000.0f, t.handle(lock));
        CHECK_FALSE(t.p(enemy).alive);
        CHECK(t.health(lock) == grim::min(health + 15.0f, 100.0f));
        CHECK(t.signature_event(kSignatureEvHeal));
        t.w->remove_player(enemy);
    }
}

TEST_CASE("archetypes: the Arcane Barrier rises, blocks movement, spells and sight, and breaks at 600 damage") {
    World t;
    const u32 wiz = t.add("wizard", kTeamCovenant, Vec3(-600, 0, 40), "wizard");
    t.look_at(wiz, Vec3(-200, 0, 0));  // the floor 400 u ahead: the wall stands across the view
    t.signature(wiz);
    const EntityHandle wall = t.barrier();
    REQUIRE(wall);
    CHECK(t.p(wiz).signature_charges == 0);
    const BarrierComponent& b = *t.w->barriers().get(wall.index());
    CHECK(b.base.x == doctest::Approx(-200.0f).epsilon(0.02));
    CHECK(b.half == Vec3(8, 128, 64));
    // It rises over 0.75 s, blocking from the first tick at its height.
    const EntityCore* e = t.w->entity(wall);
    CHECK(e->maxs.z - e->mins.z < 128.0f);
    t.run(48);
    CHECK(e->maxs.z - e->mins.z == 128.0f);
    CHECK(grim::abs(e->abs_bounds().mins.z) < 0.1f);  // on the floor (a trace stops 1/32 off it)

    const u32 runner = t.add("runner", kTeamWardens, Vec3(200, 0, 40), "warlock");
    t.cmds[runner] = stest::cmd(180.0f, 0.0f, 127);
    t.run(128);
    CHECK(t.p(runner).pm.origin.x > -200.0f + 8.0f + 15.0f);
    const Vec3 west(-500, 0, 64), east(100, 0, 64), beside(0, 400, 0);
    CHECK(t.w->trace_shot(west, east, kNullEntity).entity == wall);
    CHECK(sv_vision_blocked(*t.w, west, east));
    CHECK_FALSE(sv_vision_blocked(*t.w, west + beside, east + beside));
    // A Stormcaller bolt is stopped and damages it.
    t.cmds[runner] = stest::cmd(180.0f);
    t.give(runner, "stormcaller_staff");
    t.press(runner, Vec3(-600, 0, 64));
    CHECK(b.health < 600.0f);
    CHECK(t.health(wiz) == 100.0f);
    // Broken, it stops blocking at once and sinks away.
    t.damage(wall, 600.0f, t.handle(runner));
    CHECK_FALSE(t.w->entity(wall)->has(kEntSolid));
    CHECK_FALSE(sv_vision_blocked(*t.w, west, east));
    t.run(64);
    CHECK_FALSE(t.w->entity(wall));
}

TEST_CASE("archetypes: the Barrier is refused on a player, stands at its range, and ends after 10 s") {
    World t;
    const u32 wiz = t.add("wizard", kTeamCovenant, Vec3(-600, 0, 40), "wizard");
    const u32 other = t.add("other", kTeamWardens, Vec3(-200, 0, 40), "wizard");
    t.look_at(wiz, Vec3(-200, 0, 0));
    t.signature(wiz);
    CHECK(t.refused);
    CHECK_FALSE(t.barrier());
    CHECK(t.p(wiz).signature_charges == 1);
    stest::place(*t.w, other, Vec3(600, 600, 40));
    t.cmds[wiz] = stest::cmd(0.0f);  // level: on the floor under the point at its range
    t.signature(wiz);
    const EntityHandle wall = t.barrier();
    REQUIRE(wall);
    t.run(seconds_to_ticks(10.0f) - 4);
    REQUIRE(t.w->entity(wall));
    CHECK(t.w->entity(wall)->has(kEntSolid));
    t.run(8);
    REQUIRE(t.w->entity(wall));
    CHECK_FALSE(t.w->entity(wall)->has(kEntSolid));
    t.run(64);
    CHECK_FALSE(t.w->entity(wall));
}

TEST_CASE("archetypes: the Hex Mark: +10% damage for 4 s, seen by the caster's team, a refund on the death") {
    World t;
    const u32 lock = t.add("warlock", kTeamCovenant, Vec3(-600, 0, 40), "warlock");
    const u32 mate = t.add("mate", kTeamCovenant, Vec3(-300, 0, 40), "wizard");
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(400, 0, 40), "wizard");
    t.look_at(lock, Vec3(400, 0, 50));
    auto cast = [&] {
        t.p(lock).signature_charges = 1;
        t.signature(lock);
        t.run(29);  // 1,000 u at 3,000 u/s
    };
    // A team-mate in the way absorbs it.
    cast();
    CHECK_FALSE(t.has(enemy, kStatusMarked));
    CHECK_FALSE(t.has(mate, kStatusMarked));
    stest::place(*t.w, mate, Vec3(-300, 400, 40));
    cast();
    REQUIRE(t.has(enemy, kStatusMarked));
    CHECK(t.p(enemy).marked_by == t.handle(lock));
    CHECK((t.mode_bits(enemy) & kMbMarkedByCovenant) != 0);
    CHECK((t.mode_bits(enemy) & kMbMarkedByWardens) == 0);
    t.run(seconds_to_ticks(4.0f));
    CHECK_FALSE(t.has(enemy, kStatusMarked));
    CHECK((t.mode_bits(enemy) & (kMbMarkedByCovenant | kMbMarkedByWardens)) == 0);
    cast();
    CHECK(t.p(lock).signature_charges == 0);
    t.damage(t.handle(enemy), 20.0f, t.handle(mate), DamageType::Generic, kDamageNoWard);
    CHECK(t.health(enemy) == doctest::Approx(78.0f));
    // Killed by the caster's team while Marked: the Warlock gets the charge back.
    t.damage(t.handle(enemy), 1000.0f, t.handle(mate));
    CHECK_FALSE(t.p(enemy).alive);
    CHECK(t.p(lock).signature_charges == 1);
    CHECK(t.signature_event(kSignatureEvRefund));
}

TEST_CASE("archetypes: a blast does not pass a Barrier, nor hurt who stands behind it") {
    World t;
    const u32 wiz = t.add("wizard", kTeamCovenant, Vec3(-600, 0, 40), "wizard");
    t.look_at(wiz, Vec3(-200, 0, 0));
    t.signature(wiz);
    REQUIRE(t.barrier());
    t.run(64);
    const u32 behind = t.add("behind", kTeamCovenant, Vec3(-230, 0, 40));
    const u32 open = t.add("open", kTeamCovenant, Vec3(-130, 60, 40));
    GameWorld::RadiusDamage rd;
    rd.center = Vec3(-160, 0, 40);
    rd.radius = 200.0f;
    rd.damage = 50.0f;
    const f32 wall = t.w->barriers().get(t.barrier().index())->health;
    t.w->apply_radius_damage(rd);
    CHECK(t.health(behind) == 100.0f);
    CHECK(t.health(open) < 100.0f);
    CHECK(t.w->barriers().get(t.barrier().index())->health < wall);  // the wall itself is hit
    CHECK_FALSE(t.w->path_clear(rd.center, t.p(behind).pm.origin));
    CHECK(t.w->path_clear(rd.center, t.p(open).pm.origin));
}
