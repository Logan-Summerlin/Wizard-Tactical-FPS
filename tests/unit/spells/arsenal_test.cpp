// The arsenal's special casts in a world: channels, streams, beams and chains, auras, ricochets, fields (damage, heal,
// slow), the proximity glyph, barriers and the leap; and what the bots read from them.
#include <doctest.h>

#include "game/server/bot_arsenal.h"
#include "game/server/bot_utility.h"
#include "spell_test_util.h"

using namespace game;
using doctest::Approx;
using stest::MapBuilder;
using stest::Sim;
using stest::Vec3;

namespace {

// An empty room for the straight shots: 2048 x 2048 with two slabs: (300..320, -120..-30) in front of the stream's
// hidden target, (480..520, 40..70) between the beam's target and a closer character.
std::vector<u8> range_room() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 1024));
    b.world_box(Vec3(300, -120, 0), Vec3(320, -30, 256));
    b.world_box(Vec3(480, 40, 0), Vec3(520, 70, 256));
    b.spawn(Vec3(0, 0, 40));
    return b.build();
}

// A room with a wall slab (100..120, -200..200) for what lies on the floor.
std::vector<u8> floor_room() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 512));
    b.world_box(Vec3(100, -200, 0), Vec3(120, 200, 256));
    b.spawn(Vec3(-800, 0, 40));
    return b.build();
}

struct World : Sim {
    using Sim::Sim;

    const GameEvent* impact_on(u32 slot) const {
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::Impact && e.entity == handle(slot)) return &e;
        }
        return nullptr;
    }
    // The damage of an impact before its hit group multiplier.
    static f32 raw_damage(const GameEvent& impact, f32 head_mult) {
        return impact.fparam / hit_group_multiplier(static_cast<u8>(impact.iparam), head_mult);
    }
    bool tracer_to(u32 slot) const {
        for (u32 n = 0; const GameEvent* e = event(kSpellEvTracer, n); ++n) {
            if (e->other == handle(slot)) return true;
        }
        return false;
    }

    // Live projectiles and thrown bodies of `item`; `out`: the first one's entity index.
    u32 projectiles(const char* item, u32* out = nullptr) const {
        u32 n = 0;
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const ProjectileComponent* pc = w->projectiles().get(i);
            if (!pc || !w->entities().live(i) || pc->item != id(item) + 1u) continue;
            if (out && n == 0) *out = i;
            ++n;
        }
        return n;
    }
    // A `snare_glyph` of `owner` that lands on `floor_point` on the next tick.
    void drop_glyph(u32 owner, Vec3 floor_point) {
        SpellShot shot;
        shot.delivery = CastDelivery::Thrown;
        shot.item_id = id("snare_glyph");
        shot.origin = floor_point + Vec3(0, 0, 6);
        shot.dir = shot.aim = Vec3(0, 0, -1);
        shot.time = sub_ticks(w->tick());
        combat_spawn_thrown(*sw, handle(owner), def("snare_glyph"), shot);
    }
    u32 glyphs(u32* out = nullptr) const { return projectiles("snare_glyph", out); }
    bool armed(u32 index) const { return w->projectiles().get(index)->user[6] != 0; }

    // The standing barriers raised with `item`; `out`: the first one's entity index.
    u32 barriers(const char* item, u32* out = nullptr) const {
        u32 n = 0;
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const BarrierComponent* b = w->barriers().get(i);
            if (!b || !w->entities().live(i) || b->item != id(item) + 1u) continue;
            if (w->entities().at(i).effect_bits & kEfDead) continue;
            if (out && n == 0) *out = i;
            ++n;
        }
        return n;
    }
    const BarrierComponent& barrier(const char* item) const {
        u32 i = 0;
        REQUIRE(barriers(item, &i) > 0);
        return *w->barriers().get(i);
    }
};

}  // namespace

// ---- Channels, streams, beams, chains ----

TEST_CASE("arsenal: a channel sends one ChannelStart, no Cast per tick, a ChannelStop, and shows its effect bit") {
    World t(range_room());
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    t.give(caster, "hellfire_censer");
    t.look_at(caster, Vec3(400, 0, 60), kButtonCast);
    for (u32 i = 0; i < 20; ++i) {
        t.run();
        CHECK((t.w->entity(t.handle(caster))->effect_bits & kEfSpellChanneling) != 0);
    }
    CHECK(t.seen[kSpellEvChannelStart] == 1);
    CHECK(t.seen[kSpellEvCast] == 0);
    CHECK(t.seen[kSpellEvChannelStop] == 0);
    CHECK(t.charges(caster) == 80 - 5);
    t.look_at(caster, Vec3(400, 0, 60));
    t.run();
    CHECK(t.events(kSpellEvChannelStop) == 1);
    CHECK((t.w->entity(t.handle(caster))->effect_bits & kEfSpellChanneling) == 0);
}

TEST_CASE("arsenal: a stream tick hits every character in its cone once: range, cone, line of sight, falloff") {
    World t(range_room());
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    const u32 near = t.add("near", Vec3(150, 0, 40));
    const u32 far = t.add("far", Vec3(330, 20, 40));
    const u32 wide = t.add("wide", Vec3(200, 130, 40));      // outside the 9 degree cone
    const u32 out = t.add("out", Vec3(520, 0, 40));          // beyond 420 units
    const u32 hidden = t.add("hidden", Vec3(380, -55, 40));  // behind the slab
    t.give(caster, "hellfire_censer");
    const CastDef& cd = t.def("hellfire_censer").cast[0];
    t.look_at(caster, Vec3(400, 0, 60), kButtonCast);
    t.cmds[caster].interp_ticks = 2;  // a client 2 ticks behind
    t.run();
    const f32 lost_near = 100.0f - t.health(near);
    const f32 lost_far = 100.0f - t.health(far);
    // Linear falloff with the distance from the eye.
    CHECK(lost_near <= spell_stream_damage(cd, 150.0f - 32.0f));
    CHECK(lost_near >= spell_stream_damage(cd, 150.0f + 48.0f));
    CHECK(lost_far <= spell_stream_damage(cd, 330.0f - 32.0f));
    CHECK(lost_far >= spell_stream_damage(cd, 330.0f + 48.0f));
    for (const u32 slot : {caster, wide, out, hidden}) CHECK(t.health(slot) == 100.0f);
    CHECK(t.has(near, kStatusBurn));
    CHECK(t.sw->stats.rewinds > 0);  // lag compensated
}

TEST_CASE("arsenal: a beam ticks while held; its chain jumps to the nearest enemy in sight, for half the damage") {
    World t(range_room());
    const u32 caster = t.add("caster", Vec3(0, 0, 40), kTeamCovenant);
    const u32 a = t.add("a", Vec3(500, 0, 40), kTeamWardens);              // the beam's target
    const u32 b = t.add("b", Vec3(500, -150, 40), kTeamWardens);           // the nearest enemy in sight
    const u32 c = t.add("c", Vec3(500, -200, 40), kTeamWardens);           // farther: one jump only
    const u32 walled = t.add("walled", Vec3(500, 100, 40), kTeamWardens);  // nearer, behind the slab
    const u32 mate = t.add("mate", Vec3(440, -100, 40), kTeamCovenant);    // nearer, the caster's team
    t.give(caster, "chain_lightning_tome");
    t.look_at(caster, Vec3(500, 0, 52), kButtonCast);
    f32 raw_a = 0.0f;
    u32 beam_ticks = 0;
    for (u32 i = 0; i < 16; ++i) {
        t.run();
        if (const GameEvent* ev = t.impact_on(a)) {
            raw_a += World::raw_damage(*ev, 1.5f);
            ++beam_ticks;
        }
        CHECK_FALSE(t.tracer_to(mate));
    }
    CHECK(beam_ticks == 4);  // 16 a second
    CHECK(raw_a == Approx(4.0f * 5.5f));
    CHECK(100.0f - t.health(b) == Approx(raw_a * 0.5f));
    for (const u32 slot : {c, walled, mate}) CHECK(t.health(slot) == 100.0f);
}

TEST_CASE("arsenal: a Thunder Rod bolt chains once, within its radius") {
    World t(range_room());
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    const u32 a = t.add("a", Vec3(500, 0, 40));
    const u32 b = t.add("b", Vec3(500, -180, 40));
    const u32 c = t.add("c", Vec3(500, -260, 40));  // beyond 220 of a
    t.give(caster, "thunder_rod");
    t.look_at(caster, Vec3(500, 0, 50), kButtonCast);
    t.run();
    const GameEvent* ev = t.impact_on(a);
    REQUIRE(ev);
    CHECK(t.events(kSpellEvTracer) == 2);  // the bolt and one arc
    CHECK(100.0f - t.health(b) == Approx(World::raw_damage(*ev, 4.0f) * 0.5f));
    CHECK(t.health(c) == 100.0f);
}

// ---- Projectiles ----

TEST_CASE("arsenal: Ball Lightning passes through characters and arcs to enemies near it, never its own team") {
    World t(range_room());
    const u32 caster = t.add("caster", Vec3(-600, 0, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-200, 60, 40), kTeamWardens);
    const u32 mate = t.add("mate", Vec3(-200, -100, 40), kTeamCovenant);
    t.add("blocker", Vec3(0, 0, 40), kTeamWardens);  // in the path
    t.give(caster, "stormcaller_staff");
    t.look_at(caster, Vec3(1000, 0, 64));
    t.tap(caster, kButtonAlt);
    REQUIRE(t.events(kSpellEvProjectile) == 1);
    u32 arcs = 0, ball = 0;
    f32 farthest = -1000.0f;
    for (u32 i = 0; i < 64 * 3 && t.seen[kSpellEvExplosion] == 0; ++i) {
        t.run();
        arcs += t.tracer_to(enemy) ? 1u : 0u;
        CHECK_FALSE(t.tracer_to(mate));
        if (t.projectiles("stormcaller_staff", &ball)) farthest = t.w->entities().at(ball).origin.x;
    }
    CHECK(farthest > 40.0f);                  // past the blocker
    CHECK(t.events(kSpellEvExplosion) == 1);  // at the far wall
    CHECK(arcs >= 1);
    const f32 per_arc = t.def("stormcaller_staff").cast[1].aura.damage;
    CHECK(100.0f - t.health(enemy) == Approx(per_arc * static_cast<f32>(arcs)));
    CHECK(t.health(mate) == 100.0f);
}

TEST_CASE("arsenal: a Prism Bolt mirrors off walls twice, weaker each time, and stops at the third or at a character") {
    World t(range_room());
    const u32 caster = t.add("caster", Vec3(-400, -900, 40));
    t.give(caster, "prism_wand");
    // Meets the +x wall (x = 1024) at 45 degrees, then the +y wall ...
    const Vec3 aim(1024, t.eye(caster).y + 1424, t.eye(caster).z - 8);
    t.look_at(caster, aim);
    t.tap(caster, kButtonCast);
    u32 bolt = 0, bounces = 0;
    REQUIRE(t.projectiles("prism_wand", &bolt) == 1);
    Vec3 v = t.w->entities().at(bolt).velocity;
    for (u32 i = 0; i < 64 * 3 && t.projectiles("prism_wand"); ++i) {
        const ProjectileComponent& pc = *t.w->projectiles().get(bolt);
        const Vec3 now = t.w->entities().at(bolt).velocity;
        if (pc.user[kProjectileBounces] != bounces) {
            ++bounces;
            REQUIRE(pc.user[kProjectileBounces] == bounces);
            CHECK(now.x == Approx(bounces == 1 ? -v.x : v.x));
            CHECK(now.y == Approx(bounces == 1 ? v.y : -v.y));
            CHECK(now.z == Approx(v.z));
            CHECK(pc.direct_damage == Approx(34.0f * (bounces == 1 ? 0.8f : 0.64f)));
            v = now;
        }
        t.run();
    }
    CHECK(bounces == 2);
    CHECK(t.projectiles("prism_wand") == 0);
    // ... and a character on the way back takes the damage of one bounce.
    const u32 target = t.add("target", Vec3(824, 724, 40));
    t.run(64);
    t.tap(caster, kButtonCast);
    const GameEvent* hit = nullptr;
    for (u32 i = 0; i < 64 && !hit; ++i) {
        t.run();
        hit = t.impact_on(target);
    }
    REQUIRE(hit);
    CHECK(World::raw_damage(*hit, 2.5f) == Approx(34.0f * 0.8f));
    CHECK(100.0f - t.health(target) == Approx(hit->fparam));
}

// ---- Fields and statuses ----

TEST_CASE("arsenal: the Flame Carpet leaves a fire field where it lands and spends 24 fuel") {
    World t(range_room());
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    t.give(caster, "hellfire_censer");
    t.look_at(caster, Vec3(300, 0, 0));
    t.tap(caster, kButtonAlt);
    CHECK(t.charges(caster) == 80 - 24);
    const FieldState* field = nullptr;
    for (u32 i = 0; i < 64 * 3 && !field; ++i) {
        t.run();
        for (const FieldState& f : t.sw->fields) field = f.entity.valid() ? &f : field;
    }
    REQUIRE(field);
    CHECK((field->tag & kFieldTagFire) != 0);
    CHECK(field->radius == Approx(110.0f));
    CHECK(field->dps == Approx(28.0f));
    CHECK(field->owner == t.handle(caster));
    CHECK(grim::abs(field->center.z) < 1.0f);
}

TEST_CASE("arsenal: a Chill on a Chilled character deepens to Rime for 1 s; the slows do not multiply") {
    u32 ends[kStatusCount] = {};
    status_apply(ends, kStatusChill, 100, 1.5f);
    CHECK_FALSE(status_active(ends, kStatusRime, 100));
    CHECK(status_speed_scale(ends, 100) == Approx(0.8f));
    status_apply(ends, kStatusChill, 110, 1.5f);
    CHECK(ends[kStatusRime] == 110 + 64);
    CHECK(status_speed_scale(ends, 110) == Approx(0.55f));
    CHECK(status_speed_scale(ends, 110 + 64) == Approx(0.8f));
    // A Chill after the last one ran out starts again without Rime.
    u32 fresh[kStatusCount] = {};
    status_apply(fresh, kStatusChill, 100, 0.5f);
    status_apply(fresh, kStatusChill, 200, 0.5f);
    CHECK_FALSE(status_active(fresh, kStatusRime, 200));
    // On the server the deepening sends its own Status event.
    World t(range_room());
    const u32 v = t.add("victim", Vec3(200, 0, 40));
    for (int i = 0; i < 2; ++i) {
        combat_apply_status(*t.sw, t.handle(v), kNullEntity, t.def("frostshard_staff"), kStatusChill, 1.5f, 0.0f);
    }
    u32 rime = 0;
    for (u32 n = 0; const GameEvent* e = t.event(kSpellEvStatus, n); ++n) rime += e->id == kStatusRime ? 1u : 0u;
    CHECK(rime == 1);
}

TEST_CASE("arsenal: a heal field heals the owner's team up to 100, not enemies, and ends their Burn") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(0, -300, 40), kTeamCovenant);
    const u32 mate = t.add("mate", Vec3(40, -300, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-40, -300, 40), kTeamWardens);
    t.p(owner).health = 50.0f;
    t.p(mate).health = 99.0f;
    t.p(enemy).health = 50.0f;
    combat_apply_status(*t.sw, t.handle(mate), t.handle(enemy), t.def("sanctuary_rune"), kStatusBurn, 5.0f, 0.0f);
    REQUIRE(t.has(mate, kStatusBurn));
    t.field(owner, "sanctuary_rune", Vec3(0, -300, 0));
    t.run();
    CHECK(t.health(owner) == Approx(52.5f));  // 10 a second, every 0.25 s
    CHECK(t.health(mate) == Approx(100.0f));
    CHECK(t.health(enemy) == Approx(50.0f));
    CHECK_FALSE(t.has(mate, kStatusBurn));
    CHECK(t.sw->burns[t.handle(mate).index()].end_tick == 0);
    t.run(kFieldDamageInterval);
    CHECK(t.health(owner) == Approx(55.0f));
    CHECK(t.health(enemy) == Approx(50.0f));
    CHECK(t.seen[kSpellEvHeal] == 2);  // one a player and field
}

TEST_CASE("arsenal: a Rime field slows and grounds both teams inside, gone 0.5 s after leaving") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(0, -300, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(60, -300, 40), kTeamWardens);
    t.field(owner, "rime_rune", Vec3(0, -300, 0));
    t.run();
    for (const u32 s : {owner, enemy}) {
        CHECK(t.has(s, kStatusRime));
        CHECK(t.has(s, kStatusGrounded));
    }
    const f32 z = t.feet(enemy).z;
    t.cmds[enemy].buttons = kButtonJump;
    t.run(8);
    CHECK(t.feet(enemy).z == Approx(z));
    t.cmds[enemy].buttons = 0;
    stest::place(*t.w, enemy, Vec3(-600, 300, 40));
    t.run();
    CHECK(t.has(enemy, kStatusRime));
    t.run(seconds_to_ticks(0.5f) + 1);
    CHECK_FALSE(t.has(enemy, kStatusRime));
    CHECK_FALSE(t.has(enemy, kStatusGrounded));
    CHECK(t.has(owner, kStatusGrounded));  // still inside
    t.cmds[enemy].buttons = kButtonJump;
    t.run(4);
    CHECK(t.p(enemy).pm.velocity.z > 100.0f);
}

// ---- The proximity glyph ----

TEST_CASE("arsenal: a glyph arms 1.5 s after it settles; an enemy in its radius and in sight sets it off") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(-800, 0, 40), kTeamCovenant);
    const u32 mate = t.add("mate", Vec3(-600, 600, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-400, 600, 40), kTeamWardens);
    t.drop_glyph(owner, Vec3(-400, 300, 0));
    t.run();
    u32 g = 0;
    REQUIRE(t.glyphs(&g) == 1);
    t.run(seconds_to_ticks(1.5f) - 2);
    CHECK_FALSE(t.armed(g));
    t.run(2);
    CHECK(t.armed(g));
    // 130 u away (the radius is 96), and a team-mate on top of it.
    stest::place(*t.w, enemy, Vec3(-400, 300 + 130 + 16, 40));
    stest::place(*t.w, mate, Vec3(-400, 300, 40));
    t.run(4);
    CHECK(t.glyphs() == 1);
    stest::place(*t.w, mate, Vec3(-600, 600, 40));
    stest::place(*t.w, enemy, Vec3(-400, 300 + 80 + 16, 40));
    t.run();
    CHECK(t.glyphs() == 0);
    CHECK(t.seen[kSpellEvExplosion] == 1);
    CHECK(t.health(enemy) < 100.0f);
    CHECK(t.has(enemy, kStatusRime));
    CHECK(t.has(enemy, kStatusGrounded));
    t.run(seconds_to_ticks(2.5f) + 1);
    CHECK_FALSE(t.has(enemy, kStatusGrounded));
    // Behind the wall slab an enemy 44 u away does not count.
    t.drop_glyph(owner, Vec3(90, 0, 0));
    t.run(seconds_to_ticks(1.5f) + 2);
    stest::place(*t.w, enemy, Vec3(150, 0, 40));
    t.run(8);
    CHECK(t.glyphs() == 1);
    stest::place(*t.w, enemy, Vec3(50, 40, 40));
    t.run();
    CHECK(t.glyphs() == 0);
}

TEST_CASE("arsenal: a glyph fizzles after 75 s, as the oldest of a team's four, or in a blast") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(-800, 0, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-800, 600, 40), kTeamWardens);
    t.drop_glyph(owner, Vec3(-400, 300, 0));
    t.run(seconds_to_ticks(75.0f) - 4);
    CHECK(t.glyphs() == 1);
    t.run(4);
    CHECK(t.glyphs() == 0);
    CHECK(t.seen[kSpellEvFizzle] == 1);

    u32 oldest = 0;
    for (u32 k = 0; k < 4; ++k) {
        t.drop_glyph(owner, Vec3(-500, -600 + 200.0f * static_cast<f32>(k), 0));
        t.run(4);
        if (k == 0) REQUIRE(t.glyphs(&oldest) == 1);
    }
    const EntityHandle oldest_handle = t.w->entities().handle_of(oldest);
    CHECK(t.glyphs() == 4);
    t.run(seconds_to_ticks(1.5f));
    CHECK(t.glyphs() == 3);
    CHECK(t.seen[kSpellEvFizzle] == 2);
    CHECK_FALSE(t.w->entity(oldest_handle));

    // The blast (350 u) reaches those at y -400 and -200, not the one at y 0.
    const ItemSpellDef& thunder = t.def("thunder_rune");
    combat_explode(*t.sw, t.handle(enemy), kNullEntity, thunder, thunder.cast[0], Vec3(-500, -400, 8), Vec3(0, 0, 1),
                   true);
    u32 left = 0;
    CHECK(t.glyphs(&left) == 1);
    CHECK(t.w->entities().at(left).origin.y == Approx(0.0f));
    CHECK(t.seen[kSpellEvExplosion] == 0);
}

TEST_CASE("arsenal: a glyph that arms as the oldest goes still belongs to its owner") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(-800, 0, 40), kTeamCovenant);
    const u32 mate = t.add("mate", Vec3(-800, 300, 40), kTeamCovenant);
    // The owner's glyph is the last in the pool, so removing the oldest moves it.
    for (u32 k = 0; k < 3; ++k) {
        t.drop_glyph(mate, Vec3(-500, -900 + 150.0f * static_cast<f32>(k), 0));
        t.run(4);
    }
    t.run(seconds_to_ticks(1.5f) + 8);
    REQUIRE(t.glyphs() == 3);
    t.drop_glyph(owner, Vec3(300, 600, 0));
    const u32 enemy = t.add("enemy", Vec3(300, 600, 40), kTeamWardens);  // sets it off on the tick it arms
    EntityHandle attacker;
    for (u32 k = 0; k < 200 && !attacker; ++k) {
        t.run();
        for (const GameEvent& e : t.w->events()) {
            if (e.type == GameEventType::DamageTaken && e.entity == t.handle(enemy)) attacker = e.other;
        }
    }
    CHECK(attacker == t.handle(owner));
}

TEST_CASE("arsenal: a glyph thrown at a body falls to the floor before it arms") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(-800, 0, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-500, 0, 40), kTeamWardens);
    t.give(owner, "snare_glyph");
    t.look_at(owner, t.eye(enemy), kButtonCast);
    t.run(4);
    t.cmds[owner].buttons = 0;
    u32 glyph = 0;
    for (u32 k = 0; k < 64 && t.glyphs(&glyph) == 0; ++k) t.run();
    REQUIRE(t.glyphs(&glyph) == 1);
    for (u32 k = 0; k < 128 && t.w->entity(t.w->entities().handle_of(glyph)); ++k) {
        t.run();
        if (t.w->projectiles().get(glyph) && t.w->projectiles().get(glyph)->traj.type == TrajectoryType::Stationary)
            break;
    }
    REQUIRE(t.glyphs(&glyph) == 1);
    CHECK(t.w->entities().at(glyph).origin.z < 4.0f);
}

// ---- Barriers and the leap ----

TEST_CASE("arsenal: the Ice Wall rises under the crosshair, one a caster; without a floor in range it is refused") {
    World t(floor_room());
    const u32 caster = t.add("caster", Vec3(-800, 0, 40), kTeamWardens);
    t.give(caster, "frostshard_staff");
    const u16 charges = t.charges(caster);
    t.press(caster, t.eye(caster) + Vec3(0, 0, 1000), kButtonAlt);
    CHECK(t.barriers("frostshard_staff") == 0);
    CHECK(t.charges(caster) == charges);
    CHECK(t.seen[kSpellEvDryFire] >= 1);
    t.run(64);
    t.press(caster, Vec3(-500, 0, 0), kButtonAlt);
    REQUIRE(t.barriers("frostshard_staff") == 1);
    CHECK(t.charges(caster) == charges - 5);
    CHECK(t.barrier("frostshard_staff").base.x == Approx(-500.0f).epsilon(0.02));
    CHECK(t.barrier("frostshard_staff").half.z * 2.0f == Approx(112.0f));
    // Aimed beyond its 600 u range it stands at the range, and the old one dissolves.
    t.run(64);
    t.press(caster, Vec3(900, 0, 0), kButtonAlt);
    CHECK(t.barriers("frostshard_staff") == 1);
    CHECK(t.barrier("frostshard_staff").base.x > -400.0f);
    CHECK(t.barrier("frostshard_staff").base.x < -800.0f + 600.0f + 1.0f);
    // weak_to: fire hurts it twice as much.
    t.run(32);
    u32 wall = 0;
    REQUIRE(t.barriers("frostshard_staff", &wall) == 1);
    t.damage(t.w->entities().handle_of(wall), 10.0f, {}, DamageType::Fire);
    CHECK(t.barrier("frostshard_staff").health == Approx(230.0f));
    t.damage(t.w->entities().handle_of(wall), 10.0f);
    CHECK(t.barrier("frostshard_staff").health == Approx(220.0f));
}

TEST_CASE("arsenal: the Bulwark can be stood on and is used up; one slides off the Ice Wall") {
    for (const char* item : {"stone_bulwark", "frostshard_staff"}) {
        CAPTURE(std::string(item));
        const bool bulwark = item[0] == 's';
        World t(floor_room());
        const u32 caster = t.add("caster", Vec3(-800, 0, 40), kTeamWardens);
        const u32 other = t.add("other", Vec3(-800, 400, 40), kTeamWardens);
        t.give(caster, item);
        t.press(caster, Vec3(-500, 0, 0), bulwark ? kButtonCast : kButtonAlt);
        CHECK(t.owns(caster, item) == !bulwark);
        t.run(seconds_to_ticks(0.6f));
        const BarrierComponent b = t.barrier(item);
        const f32 top = b.base.z + b.half.z * 2.0f;
        t.p(other).pm = pmove_spawn_state(Vec3(b.base.x, b.base.y, top + 60.0f));
        t.run(seconds_to_ticks(1.5f));
        if (bulwark) {
            CHECK(t.feet(other).z == Approx(top).epsilon(0.01));
        } else {
            CHECK(t.feet(other).z < 1.0f);
        }
    }
}

TEST_CASE("arsenal: Wind Leap throws the caster away from the aim; its speed counts toward fall damage") {
    World t(floor_room());
    const u32 caster = t.add("caster", Vec3(-800, 0, 40), kTeamWardens);
    t.give(caster, "gale_staff");
    t.look_at(caster, t.feet(caster) + Vec3(1, 0, -100));
    t.tap(caster, kButtonAlt);
    CHECK(t.p(caster).pm.velocity.z > 400.0f);
    t.run(seconds_to_ticks(2.0f));
    REQUIRE(pmove_on_ground(t.p(caster).pm));
    t.look_at(caster, t.eye(caster) + Vec3(100, 0, 0));
    t.tap(caster, kButtonAlt);
    CHECK(t.p(caster).pm.velocity.x < -350.0f);
    t.run(seconds_to_ticks(3.0f));
    // 150 u in the air: a plain fall is safe, thrown down it is not.
    for (const bool leap : {false, true}) {
        CAPTURE(leap);
        t.p(caster).pm = pmove_spawn_state(Vec3(-800, 0, 190));
        t.look_at(caster, t.eye(caster) + Vec3(1, 0, 100));
        t.tap(caster, leap ? kButtonAlt : 0);
        t.run(seconds_to_ticks(1.5f));
        CHECK((t.health(caster) < 100.0f) == leap);
    }
}

// ---- What the bots read ----

TEST_CASE("arsenal bots: the alternate and utility kinds come from the definitions, not the names") {
    const World t(floor_room());
    struct Alt {
        const char* item;
        u8 cast;
        BotAltKind kind;
    };
    for (const Alt& a : {Alt{"frostshard_staff", 1, BotAltKind::Wall}, Alt{"stone_bulwark", 0, BotAltKind::ItemWall},
                         Alt{"hellfire_censer", 1, BotAltKind::Lob}, Alt{"stormcaller_staff", 1, BotAltKind::Lob},
                         Alt{"fireball_staff", 1, BotAltKind::Bomb}, Alt{"fireball_staff", 0, BotAltKind::None},
                         Alt{"gale_staff", 1, BotAltKind::None}}) {  // bots never leap
        CAPTURE(std::string(a.item));
        CHECK(bot_alt_kind(t.def(a.item).cast[a.cast], a.cast) == a.kind);
    }
    CHECK(utility_kind(t.def("rime_rune").cast[0]) == UtilityKind::Frost);
    CHECK(utility_kind(t.def("sanctuary_rune").cast[0]) == UtilityKind::Heal);
    CHECK(utility_kind(t.def("snare_glyph").cast[0]) == UtilityKind::Trap);
}

TEST_CASE("arsenal bots: a standing wall across the way is seen within reach, not beside it") {
    World t(floor_room());
    const u32 caster = t.add("caster", Vec3(-800, 0, 40), kTeamWardens);
    t.give(caster, "frostshard_staff");
    t.press(caster, Vec3(-500, 0, 0), kButtonAlt);
    REQUIRE(t.barriers("frostshard_staff") == 1);
    const Vec3 from(-700, 0, 0);
    CHECK(bot_barrier_across(*t.w, from, Vec3(-200, 0, 0), 260.0f).valid());
    CHECK_FALSE(bot_barrier_across(*t.w, from, Vec3(-200, 0, 0), 120.0f).valid());                  // beyond reach
    CHECK_FALSE(bot_barrier_across(*t.w, from, Vec3(-700, 600, 0), 260.0f).valid());                // another way
    CHECK_FALSE(bot_barrier_across(*t.w, Vec3(-700, 0, 300), Vec3(-200, 0, 300), 260.0f).valid());  // other floor
}

TEST_CASE("arsenal bots: a bot knows when it stands in its team's Rime field") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(-600, -300, 40), kTeamCovenant);
    t.field(owner, "rime_rune", Vec3(0, -300, 0));
    t.field(owner, "sanctuary_rune", Vec3(-600, 600, 0));
    t.run();
    Vec3 c;
    f32 r = 0.0f;
    REQUIRE(bot_in_slow_field(*t.w, kTeamCovenant, Vec3(30, -300, 0), &c, &r));
    CHECK(grim::length2d(c - Vec3(0, -300, 0)) < 1.0f);
    CHECK(r > 0.0f);
    CHECK_FALSE(bot_in_slow_field(*t.w, kTeamWardens, Vec3(30, -300, 0), &c, &r));  // not the other team's
    CHECK_FALSE(bot_in_slow_field(*t.w, kTeamCovenant, Vec3(0, -300 + r + 64, 0), &c, &r));
    CHECK_FALSE(bot_in_slow_field(*t.w, kTeamCovenant, Vec3(-600, 600, 0), &c, &r));  // a heal field
}

TEST_CASE("arsenal bots: an enemy sees an armed glyph it can see; its thrower's team does not count it") {
    World t(floor_room());
    const u32 owner = t.add("owner", Vec3(-800, 0, 40), kTeamCovenant);
    const u32 mate = t.add("mate", Vec3(-800, 600, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-400, 750, 40), kTeamWardens);
    t.drop_glyph(owner, Vec3(-400, 300, 0));
    t.run();
    Vec3 at;
    f32 trigger = 0.0f;
    const Vec3 near(-400, 400, 0);
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(enemy), near, 64.0f, 1500.0f, &at, &trigger));  // not armed yet
    t.run(seconds_to_ticks(1.5f));
    REQUIRE(bot_enemy_glyph_near(*t.w, t.p(enemy), near, 64.0f, 1500.0f, &at, &trigger));
    CHECK(trigger == Approx(96.0f));
    CHECK(grim::length2d(at - Vec3(-400, 300, 0)) < 8.0f);
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(mate), near, 64.0f, 1500.0f, &at, &trigger));
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(enemy), Vec3(-400, 700, 0), 64.0f, 1500.0f, &at, &trigger));
    CHECK_FALSE(bot_enemy_glyph_near(*t.w, t.p(enemy), near, 64.0f, 200.0f, &at, &trigger));  // out of sight range
}
