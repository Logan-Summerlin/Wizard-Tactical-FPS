// Arsenal v2 stage B (docs/design/arsenal-v2.md 2.8-2.11, 3.2-3.3, 5): field effects (heal, its
// cap, enemies not healed, Burn ended; slow and no-jump inside and gone 0.5 s after leaving), the
// proximity fuse (arm time, trigger radius, line of sight, lifetime, the team's three, destroyed by
// a blast, on_blast statuses), item barriers (placement and refusal, weak_to, walkable, one per
// item), the leap (impulse direction, fall damage) and the 1.20 hop cap.
#include <doctest.h>

#include <memory>
#include <string>

#include "game/server/bot_arsenal.h"
#include "game/server/bot_utility.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_combat.h"
#include "game/shared/effect_events.h"
#include "game/shared/items.h"
#include "game/shared/spell_cast.h"
#include "game/shared/status.h"
#include "spell_test_util.h"
#include "test_support.h"

using namespace game;
using stest::MapBuilder;
using stest::Vec3;

namespace {

// A 2048 x 2048 room, 512 high, with a wall slab (100..120, -200..200) for line-of-sight checks.
std::vector<grim::u8> build_room() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.world_box(Vec3(100, -200, 0), Vec3(120, 200, 256));
    b.spawn(Vec3(-800, 0, 40), 0.0f);
    return b.build("arsenal_b_test", 0xA75B);
}

// A sandbox world with the game's items and the archetypes system (it runs every barrier).
struct World {
    stest::SpellsOn on;
    std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    ItemTable items;
    std::unique_ptr<GameWorld> w;
    SpellWorld* sw = nullptr;
    u32 command = 0;
    UserCmd cmds[kMaxPlayers] = {};
    u32 seen[kSpellEvCount] = {};  // spell events of every tick run

    World() {
        sv_archetypes_init();
        REQUIRE(items.load_gdf(defs, "items.gdf").ok());
        sv_spells_set_definitions_override(defs);
        GameWorldConfig cfg;
        cfg.items = &items;
        w = stest::make_world(build_room(), cfg, "arsenal_b_test");
        sw = sv_spell_world(*w);
        REQUIRE(sw);
    }
    ~World() {
        w.reset();
        sv_spells_set_definitions_override({});
        sv_archetypes_shutdown();
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    u32 add(const char* name, u8 team, Vec3 at) {
        const i32 slot = w->add_player(name, team, false);
        REQUIRE(slot >= 0);
        const u32 s = static_cast<u32>(slot);
        stest::place(*w, s, at);
        w->player(s)->ward = 0.0f;
        return s;
    }
    u32 id(const char* item) const { return static_cast<u32>(w->items().find_id(item)); }
    const ItemSpellDef& def(const char* item) const {
        const ItemSpellDef* d = sw->spells.item(id(item));
        REQUIRE(d);
        return *d;
    }
    void give(u32 slot, const char* item) {
        REQUIRE(w->add_inventory_item(slot, static_cast<u16>(id(item))) >= 0);
        REQUIRE(stest::select_item(*w, static_cast<i32>(slot), item));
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
            for (const GameEvent& e : w->events()) {
                if (e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) < kSpellEvCount) {
                    ++seen[e.flags & kSpellEvKindMask];
                }
            }
        }
    }
    // One press of `buttons` while looking at `target`, then let go.
    void press(u32 slot, Vec3 target, u16 buttons) {
        look_at(slot, target, buttons);
        run();
        look_at(slot, target);
        run();
    }
    PlayerComponent& p(u32 slot) { return *w->player(slot); }
    bool has(u32 slot, u32 status) const { return status_active(w->player(slot)->status_end_tick, status, w->tick()); }
    Vec3 feet(u32 slot) const {
        const PmoveState& pm = w->player(slot)->pm;
        return Vec3(pm.origin.x, pm.origin.y, pmove_feet_z(pm));
    }

    // Barriers raised with `item` that still stand.
    u32 standing_barriers(const char* item) const {
        u32 n = 0;
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const BarrierComponent* b = w->barriers().get(i);
            if (b && w->entities().live(i) && b->item == id(item) + 1u &&
                !(w->entities().at(i).effect_bits & kEfDead)) {
                ++n;
            }
        }
        return n;
    }
    BarrierComponent* barrier_of(const char* item) {
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            BarrierComponent* b = w->barriers().get(i);
            if (b && w->entities().live(i) && b->item == id(item) + 1u &&
                !(w->entities().at(i).effect_bits & kEfDead)) {
                return b;
            }
        }
        return nullptr;
    }

    // A thrown `item` dropped by `owner` from 6 u above `floor_point`: it lands on the next tick.
    void drop_thrown(u32 owner, const char* item, Vec3 floor_point) {
        SpellShot shot;
        shot.delivery = CastDelivery::Thrown;
        shot.item_id = static_cast<u16>(id(item));
        shot.origin = floor_point + Vec3(0, 0, 6);
        shot.dir = Vec3(0, 0, -1);
        shot.aim = shot.dir;
        shot.time = w->tick() * kSubTicks;
        combat_spawn_thrown(*sw, w->player_handle(owner), def(item), shot);
    }
    // Live thrown entities of `item` (index), in entity order.
    u32 thrown(const char* item, u32* out = nullptr, u32 cap = 0) const {
        u32 n = 0;
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const ProjectileComponent* pc = w->projectiles().get(i);
            if (!pc || !w->entities().live(i) || pc->item != id(item) + 1u) continue;
            if (out && n < cap) out[n] = i;
            ++n;
        }
        return n;
    }
    bool armed(u32 index) const { return w->projectiles().get(index)->user[6] != 0; }
};

constexpr u16 kAlt = kButtonAlt;

}  // namespace

// ---- Definitions ---------------------------------------------------------------------------------

TEST_CASE("arsenal b: the new items and alternates parse with their primitives") {
    World t;
    const CastDef& wall = t.def("frostshard_staff").cast[1];
    CHECK(wall.delivery == CastDelivery::Barrier);
    CHECK(cast_executable(wall));
    CHECK(wall.charges_used == 5);
    CHECK(wall.barrier.enabled);
    CHECK(wall.barrier.width == 192.0f);
    CHECK(wall.barrier.health == 250.0f);
    CHECK(wall.barrier.weak_school == SpellSchool::Fire);
    CHECK(wall.barrier.weak_mult == 2.0f);
    CHECK_FALSE(wall.barrier.walkable);
    const CastDef& leap = t.def("gale_staff").cast[1];
    CHECK(leap.delivery == CastDelivery::Leap);
    CHECK(leap.self_impulse == 500.0f);
    CHECK(leap.charges_used == 2);
    const CastDef& sanctuary = t.def("sanctuary_rune").cast[0];
    CHECK(sanctuary.thrown.field.heal == 10.0f);
    CHECK(sanctuary.thrown.field.tag == kFieldTagHoly);
    const CastDef& glyph = t.def("snare_glyph").cast[0];
    CHECK(glyph.thrown.fuse == FuseKind::Proximity);
    CHECK(glyph.thrown.arm_time == 1.5f);
    CHECK(glyph.thrown.trigger_radius == 96.0f);
    CHECK(glyph.lifetime == 75.0f);
    REQUIRE(glyph.thrown.on_blast_count == 2);
    CHECK(glyph.thrown.on_blast_status[0] == kStatusRime);
    CHECK(glyph.thrown.on_blast_status[1] == kStatusGrounded);
    CHECK(glyph.thrown.on_blast_seconds[1] == 2.5f);
    const CastDef& bulwark = t.def("stone_bulwark").cast[0];
    CHECK(bulwark.delivery == CastDelivery::Barrier);
    CHECK(bulwark.barrier.walkable);
    CHECK(bulwark.barrier.health == 500.0f);
    CHECK(status_from_name("grounded") == static_cast<i32>(kStatusGrounded));
}

// ---- Field effects (2.8) -------------------------------------------------------------------------

TEST_CASE("arsenal b: a heal field heals the owner's team up to 100, not enemies, and ends their Burn") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(0, -300, 40));
    const u32 mate = t.add("mate", kTeamCovenant, Vec3(40, -300, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(-40, -300, 40));
    t.p(owner).health = 50.0f;
    t.p(mate).health = 99.0f;
    t.p(enemy).health = 50.0f;
    const ItemSpellDef& d = t.def("sanctuary_rune");
    combat_apply_status(*t.sw, t.w->player_handle(mate), t.w->player_handle(enemy), d, kStatusBurn, 5.0f, 0.0f);
    REQUIRE(t.has(mate, kStatusBurn));
    combat_spawn_field(*t.sw, t.w->player_handle(owner), d, d.cast[0], Vec3(0, -300, 0));
    t.run();
    CHECK(t.p(owner).health == doctest::Approx(52.5f));  // 10 hp/s x 0.25 s
    CHECK(t.p(mate).health == doctest::Approx(100.0f));  // capped
    CHECK(t.p(enemy).health == doctest::Approx(50.0f));  // enemies get nothing
    CHECK(t.seen[kSpellEvHeal] == 2);                    // one Heal event a slot healed (the voice line)
    CHECK_FALSE(t.has(mate, kStatusBurn));
    CHECK(t.sw->burns[t.w->player_handle(mate).index()].end_tick == 0);
    t.run(kFieldDamageInterval);
    CHECK(t.p(owner).health == doctest::Approx(55.0f));
    CHECK(t.seen[kSpellEvHeal] == 2);  // not again for the same field
    CHECK(t.p(enemy).health == doctest::Approx(50.0f));
}

TEST_CASE("arsenal b: a Rime field slows and grounds both teams inside, gone 0.5 s after leaving") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(0, -300, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(60, -300, 40));
    const ItemSpellDef& d = t.def("rime_rune");
    combat_spawn_field(*t.sw, t.w->player_handle(owner), d, d.cast[0], Vec3(0, -300, 0));
    t.run();
    for (u32 s : {owner, enemy}) {
        CHECK(t.has(s, kStatusRime));
        CHECK(t.has(s, kStatusGrounded));
    }
    // Grounded: the jump button does nothing.
    const f32 z = t.feet(enemy).z;
    t.cmds[enemy] = stest::cmd(0.0f, 0.0f, 0, 0, kButtonJump);
    t.run(8);
    CHECK(t.feet(enemy).z == doctest::Approx(z));
    CHECK(t.p(enemy).pm.velocity.z == doctest::Approx(0.0f));
    t.cmds[enemy] = stest::cmd(0.0f);
    // Out of the field: still Rimed just after leaving, free 0.5 s later.
    stest::place(*t.w, enemy, Vec3(-600, 300, 40));
    t.run();
    CHECK(t.has(enemy, kStatusRime));
    t.run(seconds_to_ticks(0.5f) + 1);
    CHECK_FALSE(t.has(enemy, kStatusRime));
    CHECK_FALSE(t.has(enemy, kStatusGrounded));
    CHECK(t.has(owner, kStatusGrounded));  // still inside
    // Free again, the jump works.
    t.cmds[enemy] = stest::cmd(0.0f, 0.0f, 0, 0, kButtonJump);
    t.run(4);
    CHECK(t.p(enemy).pm.velocity.z > 100.0f);
}

// ---- The proximity fuse (2.9) --------------------------------------------------------------------

TEST_CASE("arsenal b: a glyph arms arm_time after it settles and an enemy in its radius sets it off") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-800, 0, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(-400, 600, 40));
    t.drop_thrown(owner, "snare_glyph", Vec3(-400, 300, 0));
    t.run();
    u32 g = 0;
    REQUIRE(t.thrown("snare_glyph", &g, 1) == 1);
    CHECK_FALSE(t.armed(g));
    t.run(seconds_to_ticks(1.5f) - 2);
    CHECK_FALSE(t.armed(g));
    t.run(2);
    CHECK(t.armed(g));
    // 130 u from the glyph: outside the 96 u trigger radius.
    stest::place(*t.w, enemy, Vec3(-400, 300 + 130 + 16, 40));
    t.run(4);
    CHECK(t.thrown("snare_glyph") == 1);
    // 80 u: it goes off, and its blast gives the enemy Rime and Grounded for 2.5 s.
    const f32 hp = t.p(enemy).health;
    stest::place(*t.w, enemy, Vec3(-400, 300 + 80 + 16, 40));
    t.run();
    CHECK(t.thrown("snare_glyph") == 0);
    CHECK(t.seen[kSpellEvExplosion] == 1);
    CHECK(t.p(enemy).health < hp);
    CHECK(t.has(enemy, kStatusRime));
    CHECK(t.has(enemy, kStatusGrounded));
    t.run(seconds_to_ticks(2.5f) + 1);
    CHECK_FALSE(t.has(enemy, kStatusGrounded));
}

TEST_CASE("arsenal b: a glyph needs a clear line to its enemy and ignores the thrower's team") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-800, 0, 40));
    const u32 mate = t.add("mate", kTeamCovenant, Vec3(-600, 600, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(-400, 600, 40));
    // The glyph at x 90, the enemy behind the wall slab (100..120) at x 150: 44 u away, no line.
    t.drop_thrown(owner, "snare_glyph", Vec3(90, 0, 0));
    t.run(seconds_to_ticks(1.5f) + 2);
    stest::place(*t.w, enemy, Vec3(150, 0, 40));
    stest::place(*t.w, mate, Vec3(60, 0, 40));  // a team-mate on top of it
    t.run(8);
    CHECK(t.thrown("snare_glyph") == 1);
    stest::place(*t.w, enemy, Vec3(50, 40, 40));
    t.run();
    CHECK(t.thrown("snare_glyph") == 0);
}

TEST_CASE("arsenal b: a glyph fizzles at the end of its lifetime") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-800, 0, 40));
    t.drop_thrown(owner, "snare_glyph", Vec3(-400, 300, 0));
    t.run(seconds_to_ticks(75.0f) - 4);
    CHECK(t.thrown("snare_glyph") == 1);
    t.run(4);
    CHECK(t.thrown("snare_glyph") == 0);
    CHECK(t.seen[kSpellEvFizzle] == 1);
    CHECK(t.seen[kSpellEvExplosion] == 0);
}

TEST_CASE("arsenal b: a team has at most three armed glyphs; the oldest fizzles") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-800, 0, 40));
    t.drop_thrown(owner, "snare_glyph", Vec3(-500, -600, 0));
    t.run(4);
    u32 oldest = 0;
    REQUIRE(t.thrown("snare_glyph", &oldest, 1) == 1);
    const u32 oldest_handle = t.w->entities().handle_of(oldest).value;
    for (u32 k = 1; k < 4; ++k) {
        t.drop_thrown(owner, "snare_glyph", Vec3(-500, -600 + 200.0f * static_cast<f32>(k), 0));
        t.run(4);
    }
    REQUIRE(t.thrown("snare_glyph") == 4);
    t.run(seconds_to_ticks(1.5f));
    u32 left[4] = {};
    CHECK(t.thrown("snare_glyph", left, 4) == 3);
    CHECK(t.seen[kSpellEvFizzle] == 1);
    for (u32 i = 0; i < 3; ++i) {
        CHECK(t.w->entities().handle_of(left[i]).value != oldest_handle);  // the oldest went
        CHECK(t.armed(left[i]));
    }
}

TEST_CASE("arsenal b: a blast that reaches a glyph destroys it") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-800, 0, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(-800, 600, 40));
    t.drop_thrown(owner, "snare_glyph", Vec3(-400, 300, 0));
    t.drop_thrown(owner, "snare_glyph", Vec3(400, 300, 0));  // 800 u away: out of the blast's reach
    t.run(seconds_to_ticks(1.5f) + 2);
    REQUIRE(t.thrown("snare_glyph") == 2);
    const ItemSpellDef& thunder = t.def("thunder_rune");
    combat_explode(*t.sw, t.w->player_handle(enemy), kNullEntity, thunder, thunder.cast[0], Vec3(-400, 200, 8),
                   Vec3(0, 0, 1), true);
    u32 left = 0;
    CHECK(t.thrown("snare_glyph", &left, 1) == 1);
    CHECK(t.w->entities().at(left).origin.x > 0.0f);
    CHECK(stest::count_spell_events(*t.w, kSpellEvFizzle) == 1);
}

// ---- Barriers (2.10) -----------------------------------------------------------------------------

TEST_CASE("arsenal b: the Ice Wall rises under the crosshair; refused (charges kept) with no floor") {
    World t;
    const u32 caster = t.add("caster", kTeamWardens, Vec3(-800, 0, 40));
    t.give(caster, "frostshard_staff");
    const u32 idx = t.p(caster).held_index;
    const u16 charges = t.p(caster).spell.charges[idx];
    // Straight up: no floor within range.
    t.press(caster, spell_eye(t.p(caster).pm) + Vec3(0, 0, 1000), kAlt);
    CHECK(t.standing_barriers("frostshard_staff") == 0);
    CHECK(t.p(caster).spell.charges[idx] == charges);
    CHECK(t.seen[kSpellEvDryFire] >= 1);
    t.run(seconds_to_ticks(1.0f));
    t.press(caster, Vec3(-500, 0, 0), kAlt);
    REQUIRE(t.standing_barriers("frostshard_staff") == 1);
    CHECK(t.p(caster).spell.charges[idx] == charges - 5);
    const BarrierComponent* b = t.barrier_of("frostshard_staff");
    CHECK(b->base.x == doctest::Approx(-500.0f).epsilon(0.02));
    CHECK(b->half.z * 2.0f == doctest::Approx(112.0f));
    CHECK(b->max_health == 250.0f);
    CHECK_FALSE(b->walkable);
    // Beyond its 600 u range: the floor point is pulled in to the range.
    t.run(seconds_to_ticks(1.0f));
    t.press(caster, Vec3(900, 0, 0), kAlt);
    CHECK(t.barrier_of("frostshard_staff")->base.x < -800.0f + 600.0f + 1.0f);
}

TEST_CASE("arsenal b: one barrier per item and caster; the new one dissolves the old") {
    World t;
    const u32 caster = t.add("caster", kTeamWardens, Vec3(-800, 0, 40));
    t.give(caster, "frostshard_staff");
    t.press(caster, Vec3(-500, -200, 0), kAlt);
    REQUIRE(t.standing_barriers("frostshard_staff") == 1);
    t.run(seconds_to_ticks(1.0f));
    t.press(caster, Vec3(-500, 200, 0), kAlt);
    CHECK(t.standing_barriers("frostshard_staff") == 1);
    CHECK(t.barrier_of("frostshard_staff")->base.y > 0.0f);
}

TEST_CASE("arsenal b: weak_to scales the damage of its school") {
    World t;
    const u32 caster = t.add("caster", kTeamWardens, Vec3(-800, 0, 40));
    t.give(caster, "frostshard_staff");
    t.press(caster, Vec3(-500, 0, 0), kAlt);
    t.run(seconds_to_ticks(0.5f));
    EntityHandle wall;
    for (u32 i = 0; i < t.w->entities().high_water(); ++i) {
        if (t.w->barriers().has(i) && t.w->entities().live(i)) wall = t.w->entities().handle_of(i);
    }
    REQUIRE(wall);
    DamageInfo fire;
    fire.amount = 10.0f;
    fire.type = DamageType::Fire;
    t.w->apply_damage(wall, fire);
    CHECK(t.w->barriers().get(wall.index())->health == doctest::Approx(230.0f));
    DamageInfo plain;
    plain.amount = 10.0f;
    t.w->apply_damage(wall, plain);
    CHECK(t.w->barriers().get(wall.index())->health == doctest::Approx(220.0f));
}

TEST_CASE("arsenal b: the Bulwark can be stood on, the Ice Wall cannot; the Bulwark is used up") {
    for (const char* item : {"stone_bulwark", "frostshard_staff"}) {
        INFO(item);
        World t;
        const bool bulwark = std::string(item) == "stone_bulwark";
        const u32 caster = t.add("caster", kTeamWardens, Vec3(-800, 0, 40));
        const u32 other = t.add("other", kTeamWardens, Vec3(-800, 400, 40));
        t.give(caster, item);
        t.press(caster, Vec3(-500, 0, 0), bulwark ? static_cast<u16>(kButtonCast) : kAlt);
        REQUIRE(t.standing_barriers(item) == 1);
        if (bulwark) {  // the Bulwark left the inventory
            for (u32 i = 0; i < t.p(caster).inventory_count; ++i) CHECK(t.p(caster).inventory[i] != t.id(item));
        }
        t.run(seconds_to_ticks(0.6f));
        const BarrierComponent& b = *t.barrier_of(item);
        const f32 top = b.base.z + b.half.z * 2.0f;
        // Dropped onto the middle of its top.
        PlayerComponent& p = t.p(other);
        p.pm = pmove_spawn_state(b.base + Vec3(0, 0, b.half.z * 2.0f + 60.0f));
        t.run(seconds_to_ticks(1.5f));
        if (bulwark) {
            CHECK(t.feet(other).z == doctest::Approx(top).epsilon(0.01));
        } else {
            CHECK(t.feet(other).z < 1.0f);  // slid off to the floor
        }
    }
}

// ---- The leap (2.11) -----------------------------------------------------------------------------

TEST_CASE("arsenal b: Wind Leap throws the caster away from the aim and off the ground") {
    World t;
    const u32 caster = t.add("caster", kTeamWardens, Vec3(-800, 0, 40));
    t.give(caster, "gale_staff");
    // At the floor: up.
    t.look_at(caster, t.feet(caster) + Vec3(1, 0, -100), kAlt);
    t.run();
    CHECK(t.p(caster).pm.velocity.z > 400.0f);
    CHECK_FALSE(pmove_on_ground(t.p(caster).pm));
    t.look_at(caster, t.feet(caster) + Vec3(1, 0, -100));
    t.run(seconds_to_ticks(2.0f));
    REQUIRE(pmove_on_ground(t.p(caster).pm));
    // Level, ahead: thrown backwards (-x).
    t.look_at(caster, spell_eye(t.p(caster).pm) + Vec3(100, 0, 0), kAlt);
    t.run();
    CHECK(t.p(caster).pm.velocity.x < -350.0f);
}

TEST_CASE("arsenal b: a leap's speed counts toward fall damage as a fireball jump's does") {
    for (const bool leap : {false, true}) {
        INFO(leap);
        World t;
        const u32 caster = t.add("caster", kTeamWardens, Vec3(-800, 0, 40));
        t.give(caster, "gale_staff");
        // 150 u in the air: a plain fall lands at about 490 u/s, below sv_fall_safe (580).
        PlayerComponent& p = t.p(caster);
        p.pm = pmove_spawn_state(p.pm.origin + Vec3(0, 0, 150));
        t.look_at(caster, spell_eye(p.pm) + Vec3(1, 0, 100), leap ? kAlt : 0);  // up: thrown down
        t.run();
        t.look_at(caster, spell_eye(p.pm) + Vec3(1, 0, 100));
        t.run(seconds_to_ticks(1.5f));
        if (leap) {
            CHECK(t.p(caster).health < 100.0f);
        } else {
            CHECK(t.p(caster).health == 100.0f);
        }
    }
}

// ---- Movement (5) --------------------------------------------------------------------------------

TEST_CASE("arsenal b: the bunny-hop cap is 1.20") {
    const MoveVars v;
    CHECK(v.bhop_cap == 1.20f);
}

// ---- What the bots know of the new things (bots.md 10, arsenal-v2 6) ------------------------------

TEST_CASE("arsenal b bots: the alternate and utility kinds come from the definitions, not the names") {
    World t;
    CHECK(bot_alt_kind(t.def("frostshard_staff").cast[1], 1) == BotAltKind::Wall);
    CHECK(bot_alt_kind(t.def("stone_bulwark").cast[0], 0) == BotAltKind::ItemWall);
    CHECK(bot_alt_kind(t.def("hellfire_censer").cast[1], 1) == BotAltKind::Lob);    // Flame Carpet
    CHECK(bot_alt_kind(t.def("stormcaller_staff").cast[1], 1) == BotAltKind::Lob);  // Ball Lightning
    CHECK(bot_alt_kind(t.def("fireball_staff").cast[1], 1) == BotAltKind::Bomb);    // Cinder Bomb
    CHECK(bot_alt_kind(t.def("gale_staff").cast[1], 1) == BotAltKind::None);        // Wind Leap: never
    CHECK(bot_alt_kind(t.def("fireball_staff").cast[0], 0) == BotAltKind::None);
    CHECK(utility_kind(t.def("rime_rune").cast[0]) == UtilityKind::Frost);
    CHECK(utility_kind(t.def("sanctuary_rune").cast[0]) == UtilityKind::Heal);
    CHECK(utility_kind(t.def("snare_glyph").cast[0]) == UtilityKind::Trap);
}

TEST_CASE("arsenal b bots: a standing wall across the way is seen within reach, not beside it") {
    World t;
    const u32 caster = t.add("caster", kTeamWardens, Vec3(-800, 0, 40));
    t.give(caster, "frostshard_staff");
    t.press(caster, Vec3(-500, 0, 0), kAlt);
    REQUIRE(t.standing_barriers("frostshard_staff") == 1);
    const Vec3 from(-700, 0, 0);
    CHECK(bot_barrier_across(*t.w, from, Vec3(-200, 0, 0), 260.0f).valid());
    CHECK_FALSE(bot_barrier_across(*t.w, from, Vec3(-200, 0, 0), 120.0f).valid());                  // beyond reach
    CHECK_FALSE(bot_barrier_across(*t.w, from, Vec3(-700, 600, 0), 260.0f).valid());                // another way
    CHECK_FALSE(bot_barrier_across(*t.w, Vec3(-700, 0, 300), Vec3(-200, 0, 300), 260.0f).valid());  // other floor
}

TEST_CASE("arsenal b bots: a bot knows when it stands in its team's Rime field") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-600, -300, 40));
    const ItemSpellDef& d = t.def("rime_rune");
    combat_spawn_field(*t.sw, t.w->player_handle(owner), d, d.cast[0], Vec3(0, -300, 0));
    t.run();
    Vec3 c;
    f32 r = 0.0f;
    REQUIRE(bot_in_slow_field(*t.w, kTeamCovenant, Vec3(30, -300, 0), &c, &r));
    CHECK(grim::length2d(c - Vec3(0, -300, 0)) < 1.0f);
    CHECK(r > 0.0f);
    CHECK_FALSE(bot_in_slow_field(*t.w, kTeamWardens, Vec3(30, -300, 0), &c, &r));  // not the other team's
    CHECK_FALSE(bot_in_slow_field(*t.w, kTeamCovenant, Vec3(0, -300 + r + 64, 0), &c, &r));
    // A heal field does not count.
    const ItemSpellDef& heal = t.def("sanctuary_rune");
    combat_spawn_field(*t.sw, t.w->player_handle(owner), heal, heal.cast[0], Vec3(-600, 600, 0));
    t.run();
    CHECK_FALSE(bot_in_slow_field(*t.w, kTeamCovenant, Vec3(-600, 600, 0), &c, &r));
}

TEST_CASE("arsenal b bots: an enemy sees an armed glyph it can see; its thrower's team does not count it") {
    World t;
    const u32 owner = t.add("owner", kTeamCovenant, Vec3(-800, 0, 40));
    const u32 mate = t.add("mate", kTeamCovenant, Vec3(-800, 600, 40));
    const u32 enemy = t.add("enemy", kTeamWardens, Vec3(-400, 750, 40));
    t.drop_thrown(owner, "snare_glyph", Vec3(-400, 300, 0));
    t.run();
    Vec3 at;
    f32 trigger = 0.0f;
    const Vec3 near(-400, 400, 0);
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(enemy), near, 64.0f, 1500.0f, &at, &trigger));  // not armed yet
    t.run(seconds_to_ticks(1.5f));
    REQUIRE(t.thrown("snare_glyph") == 1);
    REQUIRE(bot_enemy_glyph_near(*t.w, t.p(enemy), near, 64.0f, 1500.0f, &at, &trigger));
    CHECK(trigger == doctest::Approx(96.0f));
    CHECK(grim::length2d(at - Vec3(-400, 300, 0)) < 8.0f);
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(mate), near, 64.0f, 1500.0f, &at, &trigger));
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(enemy), Vec3(-400, 700, 0), 64.0f, 1500.0f, &at, &trigger));
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(enemy), near, 64.0f, 200.0f, &at, &trigger));  // out of sight range
}
