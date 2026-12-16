// Archetypes (MVP M8; docs/design/archetypes.md): the definitions and their
// built-in copy, picks and the team limit, a charge per life, the passives
// (Studious, Soul Siphon), the Arcane Barrier (placement, rise, blocking
// movement, shots and sight, health, duration, refusals) and the Hex Mark
// (the Mark, +10% damage taken, seen by the caster's team, the refund).
#include <doctest.h>

#include "game/server/sv_archetypes.h"
#include "game/server/sv_combat.h"
#include "game/shared/effect_events.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"
#include "spell_test_util.h"
#include "test_support.h"

using namespace game;
using stest::MapBuilder;
using stest::Vec3;

namespace {

// A 2048 x 2048 room, 512 high.
std::vector<grim::u8> build_room() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.spawn(Vec3(-800, 0, 40), 0.0f);
    return b.build("archetype_test", 0xA4C4);
}

// A sandbox world with the game's items and archetypes on.
struct World {
    stest::SpellsOn on;
    std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    std::string arch = grim_test::read_source_text("content/defs/archetypes.gdf");
    ItemTable items;
    std::unique_ptr<GameWorld> w;
    u32 command = 0;
    UserCmd cmds[kMaxPlayers] = {};

    explicit World(u32 limit = 2) {
        sv_archetypes_init();
        sv_archetypes_set_definitions_override(arch);
        REQUIRE(items.load_gdf(defs, "items.gdf").ok());
        sv_spells_set_definitions_override(defs);
        GameWorldConfig cfg;
        cfg.items = &items;
        cfg.rules.archetypes = 1;
        cfg.rules.archetype_limit = limit;
        cfg.rules.cheats = 1;
        w = stest::make_world(build_room(), cfg, "archetype_test");
    }
    ~World() {
        w.reset();
        sv_spells_set_definitions_override({});
        sv_archetypes_set_definitions_override({});
        sv_archetypes_shutdown();
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    u32 add(const char* name, u8 team, Vec3 at, const char* archetype) {
        const i32 slot = w->add_player(name, team, false);
        REQUIRE(slot >= 0);
        const u32 s = static_cast<u32>(slot);
        stest::place(*w, s, at);
        if (archetype) REQUIRE(w->player_action(s, PlayerAction::Archetype, archetype_arg(archetype)));
        look(s, 0.0f);
        return s;
    }
    static u16 archetype_arg(const char* name) { return static_cast<u16>(sv_archetype_find(name) + 1); }
    void look(u32 slot, f32 yaw, f32 pitch = 0.0f, u16 buttons = 0) {
        cmds[slot] = stest::cmd(yaw, pitch, 0, 0, buttons);
    }
    void look_at(u32 slot, Vec3 target, u16 buttons = 0) {
        const grim::Angles a = grim::vec_to_angles(target - spell_eye(w->player(slot)->pm));
        cmds[slot] = stest::cmd(a.yaw, a.pitch, 0, 0, buttons);
    }
    void run(u32 ticks = 1) {
        for (u32 t = 0; t < ticks; ++t) {
            for (u32 slot = 0; slot < kMaxPlayers; ++slot) {
                if (!w->player(slot)) continue;
                UserCmd c = cmds[slot];
                c.command_number = ++command;
                c.tick = w->tick();
                w->set_player_cmd(slot, c);
            }
            w->run_tick();
        }
    }
    // Presses and lets go of the signature key.
    void signature(u32 slot) {
        cmds[slot].buttons = static_cast<u16>(cmds[slot].buttons | kButtonSpell);
        run();
        cmds[slot].buttons = static_cast<u16>(cmds[slot].buttons & ~kButtonSpell);
        run();
    }
    PlayerComponent& p(u32 slot) { return *w->player(slot); }
    EntityHandle barrier() const {
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            if (w->barriers().has(i) && w->entities().live(i)) return w->entities().handle_of(i);
        }
        return kNullEntity;
    }
    bool event(i32 result) const {
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) == kSpellEvSignature &&
                e.iparam == result) {
                return true;
            }
        }
        return false;
    }
};

}  // namespace

TEST_CASE("archetypes: the file parses; the built-in table equals its playable part") {
    ArchetypeTable file;
    REQUIRE(file.load_gdf(grim_test::read_source_text("content/defs/archetypes.gdf"), "archetypes.gdf").ok());
    CHECK(file.warnings() == 0);
    ArchetypeTable builtin;
    builtin.load_builtin();
    CHECK(builtin.warnings() == 0);
    CHECK(file.sim_hash() == builtin.sim_hash());
    CHECK(file.count() == 6);
    CHECK(file.playable_count() == 2);
    CHECK(file.limit_per_team() == 2);
    const i32 wizard = file.find_id("wizard");
    const i32 warlock = file.find_id("warlock");
    REQUIRE(wizard >= 0);
    REQUIRE(warlock >= 0);
    CHECK(file.at(static_cast<u32>(wizard)).playable);
    CHECK(file.at(static_cast<u32>(wizard)).passive.recharge_time_mult == 0.85f);
    CHECK(file.at(static_cast<u32>(warlock)).passive.heal_on_kill == 15.0f);
    for (const char* later : {"mage", "necromancer", "knight", "archer"}) {
        INFO(later);
        const i32 id = file.find_id(later);
        REQUIRE(id >= 0);
        CHECK_FALSE(file.at(static_cast<u32>(id)).playable);
    }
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

TEST_CASE("archetypes: a block without a valid name is ignored (fuzz regression)") {
    // A nameless archetype broke the table's "every archetype has a name"
    // rule, and a nameless signature was the one an archetype without a
    // signature key resolved to.
    ArchetypeTable t;
    REQUIRE(t.load_gdf("archetype {\n}\n"
                       "archetype a_name_of_thirty_two_characters_ {\n}\n"
                       "signature {\n delivery projectile\n}\n"
                       "archetype plain {\n}\n",
                       "t.gdf")
                .ok());
    CHECK(t.warnings() == 3);
    REQUIRE(t.count() == 1);
    CHECK(t.at(0).name.view() == "plain");
    CHECK(t.signature_count() == 0);
    CHECK(t.signature_of(0) == nullptr);
    CHECK_FALSE(t.at(0).playable);
}

TEST_CASE("archetypes: off (Classic), nobody gets one; on, a pick respects the team's limit") {
    SUBCASE("Classic") {
        World t;
        t.w->set_rules([&] {
            GameRules r = t.w->rules();
            r.archetypes = 0;
            return r;
        }());
        const i32 slot = t.w->add_player("classic", kTeamCovenant, false);
        REQUIRE(slot >= 0);
        CHECK(t.p(static_cast<u32>(slot)).archetype == 0);
        CHECK(t.p(static_cast<u32>(slot)).signature_charges == 0);
        CHECK(t.w->config_strings().get(kCsArchetypes).empty());
    }
    SUBCASE("limit 1") {
        World t(1);
        const u32 a = t.add("a", kTeamCovenant, Vec3(-600, -200, 40), "wizard");
        const u32 b = t.add("b", kTeamCovenant, Vec3(-600, 0, 40), nullptr);
        const u32 c = t.add("c", kTeamCovenant, Vec3(-600, 200, 40), nullptr);
        CHECK(t.p(a).archetype == World::archetype_arg("wizard"));
        // b spawned with a random archetype the limit allows: the Warlock; c gets none.
        CHECK(t.p(b).archetype == World::archetype_arg("warlock"));
        CHECK(t.p(c).archetype == 0);
        // Asking for the Wizard again is refused and keeps what b has.
        t.w->player_action(b, PlayerAction::Archetype, World::archetype_arg("wizard"));
        CHECK(t.event(kSignatureEvPickRefused));
        CHECK(t.p(b).archetype == World::archetype_arg("warlock"));
        // The other team has its own limit.
        const u32 d = t.add("d", kTeamWardens, Vec3(600, 0, 40), "wizard");
        CHECK(t.p(d).archetype == World::archetype_arg("wizard"));
        t.run();
        const std::string_view cs = t.w->config_strings().get(kCsArchetypes);
        REQUIRE(cs.size() == kMaxPlayers * 2);
        CHECK(cs[a * 2] == static_cast<char>('0' + World::archetype_arg("wizard")));
        CHECK(cs[a * 2 + 1] == '1');
        CHECK(cs[c * 2] == '0');
    }
}

TEST_CASE("archetypes: one signature charge per life; casts need a charge") {
    World t;
    const u32 lock = t.add("warlock", kTeamCovenant, Vec3(-600, 0, 40), "warlock");
    CHECK(t.p(lock).signature_charges == 1);
    t.signature(lock);
    CHECK(t.p(lock).signature_charges == 0);
    t.cmds[lock].buttons = kButtonSpell;
    t.run();
    CHECK(t.event(kSignatureEvRefused));
    t.cmds[lock].buttons = 0;
    t.run();
    CHECK(t.p(lock).signature_charges == 0);
    // A new life restores the charge.
    REQUIRE(t.w->kill_player(lock));
    t.run(64 * 4);
    REQUIRE(t.p(lock).alive);
    CHECK(t.p(lock).signature_charges == 1);
}

TEST_CASE("archetypes: Studious recharges 15% faster; Soul Siphon heals 15 on a kill") {
    World t;
    const u32 wiz = t.add("wizard", kTeamCovenant, Vec3(-600, -200, 40), "wizard");
    const u32 lock = t.add("warlock", kTeamCovenant, Vec3(-600, 200, 40), "warlock");
    CHECK(sv_archetype_recharge_scale(*t.w, t.p(wiz)) == 0.85f);
    CHECK(sv_archetype_recharge_scale(*t.w, t.p(lock)) == 1.0f);
    const u16 storm = static_cast<u16>(t.items.find_id("stormcaller_staff") + 1);
    u32 recharge[2] = {};
    const u32 slots[2] = {wiz, lock};
    for (u32 k = 0; k < 2; ++k) {
        const u32 s = slots[k];
        REQUIRE(t.w->player_action(s, PlayerAction::Give, storm));
        t.run(64);
        t.look(s, 180.0f, 0.0f, kButtonCast);  // one bolt into the wall
        t.run();
        t.look(s, 180.0f);
        t.run(40);
        t.look(s, 180.0f, 0.0f, kButtonRecharge);
        t.run();
        recharge[k] = t.p(s).spell.recharge_end_tick - (t.w->tick() - 1u);
        t.look(s, 180.0f);
    }
    // Stormcaller: 2.5 s; the Wizard 2.125 s.
    CHECK(recharge[1] == seconds_to_ticks(2.5f));
    CHECK(recharge[0] == seconds_to_ticks(2.5f * 0.85f));

    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(600, 0, 40), "wizard");
    t.p(lock).health = 50.0f;
    DamageInfo kill;
    kill.amount = 1000.0f;
    kill.attacker = t.w->player_handle(lock);
    t.w->apply_damage(t.w->player_handle(enemy), kill);
    CHECK_FALSE(t.p(enemy).alive);
    CHECK(t.p(lock).health == 65.0f);
    CHECK(t.event(kSignatureEvHeal));
    // Never above 100.
    const u32 enemy2 = t.add("enemy2", kTeamWardens, Vec3(600, 200, 40), "warlock");
    t.p(lock).health = 95.0f;
    t.w->apply_damage(t.w->player_handle(enemy2), kill);
    CHECK(t.p(lock).health == 100.0f);
}

TEST_CASE("archetypes: the Arcane Barrier rises, blocks movement, spells and sight, breaks at 600, ends after 10 s") {
    World t;
    const u32 wiz = t.add("wizard", kTeamCovenant, Vec3(-600, 0, 40), "wizard");
    // Aim at the floor 400 u ahead (eye at z 64): the wall stands across the view (spans y).
    t.look_at(wiz, Vec3(-200, 0, 0));
    t.signature(wiz);
    const EntityHandle wall = t.barrier();
    REQUIRE(wall);
    CHECK(t.p(wiz).signature_charges == 0);
    const BarrierComponent& b = *t.w->barriers().get(wall.index());
    CHECK(b.base.x == doctest::Approx(-200.0f).epsilon(0.02));
    CHECK(b.half.x == 8.0f);
    CHECK(b.half.y == 128.0f);
    CHECK(b.half.z == 64.0f);
    // It rises over 0.75 s, blocking from the first tick at its height.
    const EntityCore* e = t.w->entity(wall);
    CHECK(e->maxs.z - e->mins.z < 128.0f);
    t.run(48);
    e = t.w->entity(wall);
    CHECK(e->maxs.z - e->mins.z == 128.0f);
    CHECK(grim::abs(e->abs_bounds().mins.z) < 0.1f);  // on the floor (a trace stops 1/32 off it)

    // Movement: a player running into it stops at it.
    const u32 runner = t.add("runner", kTeamWardens, Vec3(200, 0, 40), "warlock");
    t.cmds[runner] = stest::cmd(180.0f, 0.0f, 127);
    t.run(128);
    CHECK(t.p(runner).pm.origin.x > -200.0f + 8.0f + 15.0f);
    t.cmds[runner] = stest::cmd(180.0f);

    // Shots: a trace through it hits it; sight: it hides one side from the other.
    const Vec3 a(-500, 0, 64);
    const Vec3 c(100, 0, 64);
    const WorldTrace tr = t.w->trace_shot(a, c, kNullEntity);
    CHECK(tr.entity == wall);
    CHECK(sv_vision_blocked(*t.w, a, c));
    CHECK_FALSE(sv_vision_blocked(*t.w, Vec3(-500, 400, 64), Vec3(100, 400, 64)));

    // A Stormcaller bolt is stopped (no penetration) and damages it at face value.
    const u16 storm = static_cast<u16>(t.items.find_id("stormcaller_staff") + 1);
    REQUIRE(t.w->player_action(runner, PlayerAction::Give, storm));
    t.run(64);
    const f32 before = t.w->barriers().get(wall.index())->health;
    t.look_at(runner, Vec3(-600, 0, 64), kButtonCast);
    t.run();
    t.look_at(runner, Vec3(-600, 0, 64));
    t.run();
    CHECK(t.w->barriers().get(wall.index())->health < before);
    CHECK(t.p(wiz).health == 100.0f);

    // 600 damage breaks it: it stops blocking at once and sinks away.
    DamageInfo big;
    big.amount = 600.0f;
    big.attacker = t.w->player_handle(runner);
    t.w->apply_damage(wall, big);
    CHECK_FALSE(t.w->entity(wall)->has(kEntSolid));
    CHECK_FALSE(sv_vision_blocked(*t.w, a, c));
    t.run(64);
    CHECK_FALSE(t.w->entity(wall));
}

TEST_CASE("archetypes: the Barrier ends after its duration; refused casts keep the charge") {
    World t;
    const u32 wiz = t.add("wizard", kTeamCovenant, Vec3(-600, 0, 40), "wizard");
    SUBCASE("duration") {
        t.look_at(wiz, Vec3(-200, 0, 0));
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
    SUBCASE("a player where it would stand") {
        const u32 other = t.add("other", kTeamWardens, Vec3(-200, 0, 40), "wizard");
        GRIM_UNUSED(other);
        t.look_at(wiz, Vec3(-200, 0, 0));
        t.cmds[wiz].buttons = kButtonSpell;
        t.run();
        t.cmds[wiz].buttons = 0;
        t.run();
        CHECK(t.event(kSignatureEvRefused));
        CHECK_FALSE(t.barrier());
        CHECK(t.p(wiz).signature_charges == 1);
    }
    SUBCASE("too far") {
        t.look(wiz, 0.0f, 0.0f);  // level: the wall 900 u ahead is far; the floor under it is too
        t.cmds[wiz].buttons = kButtonSpell;
        t.run();
        t.cmds[wiz].buttons = 0;
        t.run();
        CHECK(t.barrier());  // 900 u ahead into the air: the floor under that point (within range)
        CHECK(t.p(wiz).signature_charges == 0);
    }
}

TEST_CASE("archetypes: the Hex Mark Marks an enemy: +10% damage, seen by the caster's team, a refund on its death") {
    World t;
    const u32 lock = t.add("warlock", kTeamCovenant, Vec3(-600, 0, 40), "warlock");
    const u32 mate = t.add("mate", kTeamCovenant, Vec3(-600, 300, 40), "wizard");
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(400, 0, 40), "wizard");
    t.look_at(lock, Vec3(400, 0, 50));
    t.cmds[lock].buttons = kButtonSpell;
    t.run();
    t.cmds[lock].buttons = 0;
    CHECK(t.p(lock).signature_charges == 0);
    t.run(30);  // 1,000 u at 3,000 u/s
    REQUIRE(status_active(t.p(enemy).status_end_tick, kStatusMarked, t.w->tick()));
    CHECK(t.p(enemy).marked_by == t.w->player_handle(lock));
    const EntityCore& ee = t.w->entities().at(GameWorld::player_entity_index(enemy));
    CHECK((ee.mode_bits & kMbMarkedByCovenant) != 0);
    CHECK((ee.mode_bits & kMbMarkedByWardens) == 0);
    // +10% from every source.
    DamageInfo hit;
    hit.amount = 20.0f;
    hit.attacker = t.w->player_handle(mate);
    hit.flags = kDamageNoWard;
    t.w->apply_damage(t.w->player_handle(enemy), hit);
    CHECK(t.p(enemy).health == doctest::Approx(78.0f));
    // Killed by the caster's team while Marked: the Warlock gets the charge back.
    hit.amount = 1000.0f;
    t.w->apply_damage(t.w->player_handle(enemy), hit);
    CHECK_FALSE(t.p(enemy).alive);
    CHECK(t.p(lock).signature_charges == 1);
    CHECK(t.event(kSignatureEvRefund));
}

TEST_CASE("archetypes: the Hex Mark lapses after 4 s and is absorbed by a teammate in the way") {
    World t;
    const u32 lock = t.add("warlock", kTeamCovenant, Vec3(-600, 0, 40), "warlock");
    const u32 mate = t.add("mate", kTeamCovenant, Vec3(-300, 0, 40), "wizard");
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(400, 0, 40), "wizard");
    t.look_at(lock, Vec3(400, 0, 50));
    t.cmds[lock].buttons = kButtonSpell;
    t.run();
    t.cmds[lock].buttons = 0;
    t.run(30);
    CHECK_FALSE(status_active(t.p(enemy).status_end_tick, kStatusMarked, t.w->tick()));
    CHECK_FALSE(status_active(t.p(mate).status_end_tick, kStatusMarked, t.w->tick()));
    // Now with a clear line; the Mark lasts 4 s.
    t.p(lock).signature_charges = 1;
    stest::place(*t.w, mate, Vec3(-300, 400, 40));
    t.cmds[lock].buttons = kButtonSpell;
    t.run();
    t.cmds[lock].buttons = 0;
    t.run(30);
    REQUIRE(status_active(t.p(enemy).status_end_tick, kStatusMarked, t.w->tick()));
    t.run(seconds_to_ticks(4.0f));
    CHECK_FALSE(status_active(t.p(enemy).status_end_tick, kStatusMarked, t.w->tick()));
    const EntityCore& ee = t.w->entities().at(GameWorld::player_entity_index(enemy));
    CHECK((ee.mode_bits & (kMbMarkedByCovenant | kMbMarkedByWardens)) == 0);
}
