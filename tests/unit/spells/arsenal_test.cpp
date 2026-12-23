// Arsenal v2 stage A (docs/design/arsenal-v2.md 2.1-2.7, 2.12): channels (fuel, a new press,
// refill), the stream (cone, range, line of sight, falloff, once per tick per character), the
// beam and chains (nearest enemy, team, line of sight, damage per jump, count), auras (pulses,
// pass_through, the caster's team exempt), ricochets (reflection, bounce count, damage per
// bounce, a character stops it), a field where a projectile lands, the deepening Chill, the
// movement-state spread of beam ticks and new projectiles, and the definitions of the new keys.
#include <doctest.h>

#include <memory>
#include <string>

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

// A 4096 x 2048 room, 1024 high, and two wall slabs: (300..320, -120..-30) in front of the stream's
// hidden target, (480..520, 40..70) between the beam's target and a closer character.
std::vector<grim::u8> build_arsenal_map() {
    MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 1024));
    b.world_box(Vec3(300, -120, 0), Vec3(320, -30, 256));
    b.world_box(Vec3(480, 40, 0), Vec3(520, 70, 256));
    b.spawn(Vec3(0, 0, 40), 0.0f);
    return b.build("arsenal_test", 0xA75A);
}

// A sandbox world with the game's items (content/defs/items.gdf).
struct World {
    stest::SpellsOn on;
    std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    ItemTable items;
    std::unique_ptr<GameWorld> w;
    SpellWorld* sw = nullptr;

    World() {
        REQUIRE(items.load_gdf(defs, "items.gdf").ok());
        sv_spells_set_definitions_override(defs);
        GameWorldConfig cfg;
        cfg.items = &items;
        w = stest::make_world(build_arsenal_map(), cfg, "arsenal_test");
        sw = sv_spell_world(*w);
        REQUIRE(sw);
    }
    ~World() {
        w.reset();
        sv_spells_set_definitions_override({});
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    u32 add(const char* name, Vec3 at, u8 team = kTeamNone) {
        const i32 slot = w->add_player(name, team, false);
        REQUIRE(slot >= 0);
        stest::place(*w, static_cast<u32>(slot), at);
        PlayerComponent* p = w->player(static_cast<u32>(slot));
        p->ward = 0.0f;
        return static_cast<u32>(slot);
    }
    void give(u32 slot, const char* item) {
        REQUIRE(w->add_inventory_item(slot, static_cast<u16>(w->items().find_id(item))) >= 0);
        REQUIRE(stest::select_item(*w, static_cast<i32>(slot), item));
    }
    const CastDef& cast(const char* item, u32 k) const {
        const ItemSpellDef* d = sw->spells.item(static_cast<u32>(w->items().find_id(item)));
        REQUIRE(d);
        return d->cast[k];
    }
    f32 health(u32 slot) const { return w->player(slot)->health; }
    // One tick: `slot` looks at `target` (eye height) with `buttons`; everybody else idles.
    void aim_tick(u32 slot, Vec3 target, u16 buttons, f32 pitch_offset = 0.0f) {
        const grim::Angles a = grim::vec_to_angles(target - spell_eye(w->player(slot)->pm));
        UserCmd c = stest::cmd(a.yaw, a.pitch + pitch_offset, 0, 0, buttons);
        c.interp_ticks = 2;  // what a client 2 ticks behind sees: human casts are lag compensated
        stest::tick(*w, static_cast<i32>(slot), c);
    }
    u32 events(u8 kind) const { return stest::count_spell_events(*w, kind); }
    bool tracer_to(u32 slot) const {
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) == kSpellEvTracer &&
                e.other == w->player_handle(slot)) {
                return true;
            }
        }
        return false;
    }
    const GameEvent* impact_on(u32 slot) const {
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::Impact && e.entity == w->player_handle(slot)) return &e;
        }
        return nullptr;
    }
};

Vec3 eye_level(Vec3 at) { return at + Vec3(0, 0, 20); }

}  // namespace

// ---- Definitions -----------------------------------------------------------------------------------

TEST_CASE("arsenal: the stage A items parse with their primitives") {
    World t;
    const CastDef& stream = t.cast("hellfire_censer", 0);
    CHECK(stream.delivery == CastDelivery::Stream);
    CHECK(stream.channel);
    CHECK(stream.automatic);
    CHECK(cast_executable(stream));
    CHECK(stream.interval == doctest::Approx(0.0625f));
    CHECK(stream.range == doctest::Approx(420.0f));
    CHECK(stream.falloff_base == doctest::Approx(0.6f));
    CHECK(spell_stream_damage(stream, 0.0f) == doctest::Approx(6.0f));
    CHECK(spell_stream_damage(stream, 420.0f) == doctest::Approx(3.6f));
    CHECK(spell_stream_damage(stream, 210.0f) == doctest::Approx(4.8f));
    const CastDef& carpet = t.cast("hellfire_censer", 1);
    CHECK(carpet.thrown.field.enabled);
    CHECK(carpet.thrown.field.tag == kFieldTagFire);
    CHECK(carpet.charges_used == 24);
    const CastDef& beam = t.cast("chain_lightning_tome", 0);
    CHECK(beam.delivery == CastDelivery::Beam);
    CHECK(cast_executable(beam));
    CHECK(beam.chain.count == 1);
    CHECK(beam.chain.radius == doctest::Approx(220.0f));
    CHECK(beam.penetration == 0);
    const CastDef& ball = t.cast("stormcaller_staff", 1);
    CHECK(ball.pass_through);
    CHECK(ball.aura.enabled);
    CHECK(ball.aura.interval == doctest::Approx(0.25f));
    CHECK(t.cast("stormcaller_staff", 0).chain.damage_mult == doctest::Approx(0.4f));
    CHECK(t.cast("thunder_rod", 0).chain.count == 1);
    CHECK(t.cast("prism_wand", 0).bounces == 2);
    CHECK(t.cast("prism_wand", 0).bounce_mult == doctest::Approx(0.8f));
    CHECK(t.cast("arcane_lancet", 1).bounces == 3);
    CHECK_FALSE(t.cast("arcane_lancet", 1).hit_groups);
}

TEST_CASE("arsenal: bad values of the new keys warn, clamp or drop the key") {
    ItemTable items;
    items.load_builtin();
    SpellTable spells;
    const char* gdf = R"GDF(
item hex_wand {
    primary_cast {
        delivery    hitscan
        channel     maybe
        chain       { count 99  radius 220  damage_mult 2  jumps 3 }
    }
}
item warden_wand {
    primary_cast {
        delivery    projectile
        speed       1000
        bounces     40
        bounce_mult 1.5
        aura        { radius 150  damage 8  interval 0  colour 1 }
        tick_rate   500
    }
}
item stormcaller_staff {
    primary_cast {
        delivery    hitscan
        channel     true
        aura        { radius 150  damage 8 }
    }
}
)GDF";
    REQUIRE(spells.load_gdf(gdf, "bad.gdf", items).ok());
    // channel maybe, chain count, damage_mult, jumps; bounces, bounce_mult, aura interval, colour,
    // tick_rate; a channelled hitscan, an aura on a hitscan.
    CHECK(spells.warnings() == 11);
    const CastDef& hex = spells.item(static_cast<u32>(items.find_id("hex_wand")))->cast[0];
    CHECK_FALSE(hex.channel);
    CHECK(hex.chain.count == 8);
    CHECK(hex.chain.damage_mult == 1.0f);
    const CastDef& ward = spells.item(static_cast<u32>(items.find_id("warden_wand")))->cast[0];
    CHECK(ward.bounces == 16);
    CHECK(ward.bounce_mult == 1.0f);
    CHECK(ward.aura.interval == doctest::Approx(0.015625f));
    CHECK(ward.interval == doctest::Approx(1.0f / 64.0f));
    const CastDef& storm = spells.item(static_cast<u32>(items.find_id("stormcaller_staff")))->cast[0];
    CHECK_FALSE(storm.channel);
    CHECK_FALSE(storm.aura.enabled);
    // The new values are in the simulation hash.
    SpellTable plain;
    REQUIRE(plain.load_gdf("item warden_wand { primary_cast { delivery projectile  speed 1000 } }", "plain.gdf", items)
                .ok());
    CHECK(plain.item_hash(static_cast<u32>(items.find_id("warden_wand"))) !=
          spells.item_hash(static_cast<u32>(items.find_id("warden_wand"))));
}

// ---- Channels (shared cast step) ---------------------------------------------------------------------

namespace {

constexpr const char* kChannelGdf = R"GDF(
item hex_wand {
    school      fire
    move_speed  240
    resource { type per_charge  charges 8  reserve 16  recharge_time 0.0625  recharge_start 0.5 }
    primary_cast {
        delivery    stream
        channel     true
        interval    0.0625
        range       400
        cone_angle  9
        damage      6
    }
}
)GDF";

struct ChannelFixture {
    ItemTable items;
    std::unique_ptr<SpellTable> spells = std::make_unique<SpellTable>();
    MoveVars vars = move_vars_default();
    SpellCaster caster;
    PlayerSpellState st;
    u32 tick = 100;
    u32 number = 0;

    ChannelFixture() {
        items.load_builtin();
        REQUIRE(spells->load_gdf(kChannelGdf, "channel.gdf", items).ok());
        REQUIRE(spells->warnings() == 0);
        caster.pm = pmove_spawn_state(Vec3(0, 0, 36.03125f));
        caster.pm.flags |= kPmOnGround;
        caster.inventory_count = 1;
        caster.inventory[0] = static_cast<u16>(items.find_id("hex_wand"));
        caster.held_index = 0;
        caster.item_speed = 240.0f;
        spell_state_reset(*spells, caster.inventory, 1, 0, st);
        step(0);
    }
    SpellStepResult step(u16 buttons) {
        UserCmd c{};
        c.command_number = ++number;
        c.tick = tick;
        c.buttons = buttons;
        SpellStepParams p{spells.get(), &vars, 0x1234, tick};
        SpellStepResult r;
        spell_step(p, caster, c, st, &r);
        ++tick;
        return r;
    }
    u16 fuel() const { return st.charges[0]; }
};

}  // namespace

TEST_CASE("arsenal: a channel ticks every interval while held, spends one fuel per tick and needs a press") {
    ChannelFixture f;
    REQUIRE(f.fuel() == 8);
    u32 shots = 0;
    // 8 fuel at 1 per 4 ticks: ticks 0, 4, ... 28 cast, then the channel ends.
    for (u32 t = 0; t < 32; ++t) {
        const SpellStepResult r = f.step(kButtonCast);
        shots += r.shot_count;
        INFO("tick " << t);
        CHECK(r.shot_count == (t % 4 == 0 ? 1u : 0u));
        CHECK((r.events & kStepChanneling) != 0);
        CHECK((r.events & kStepCast) == (t % 4 == 0 ? kStepCast : 0u));
    }
    CHECK(shots == 8);
    CHECK(f.fuel() == 0);
    // Empty: the channel is over and the refill starts (0.5 s + one charge = 36 ticks).
    const SpellStepResult empty = f.step(kButtonCast);
    CHECK(empty.shot_count == 0);
    CHECK((empty.events & kStepChanneling) == 0);
    CHECK(f.st.recharge_end_tick == f.tick - 1 + 36);
    // Fuel comes back while the trigger stays down, but the channel needs a new press.
    for (u32 t = 0; t < 60; ++t) CHECK(f.step(kButtonCast).shot_count == 0);
    CHECK(f.fuel() > 0);
    f.step(0);
    const SpellStepResult again = f.step(kButtonCast);
    CHECK(again.shot_count == 1);
    CHECK((again.events & kStepChanneling) != 0);
    // Letting go ends it at once.
    CHECK((f.step(0).events & kStepChanneling) == 0);
}

TEST_CASE("arsenal: fuel refills by itself after recharge_start; a press interrupts the refill") {
    ChannelFixture f;
    for (u32 t = 0; t < 8; ++t) f.step(kButtonCast);  // 2 ticks of fuel
    CHECK(f.fuel() == 6);
    // Released: the refill starts once the next tick is due (4 ticks after the last cast) ...
    u32 start_tick = 0;
    for (u32 t = 0; t < 8 && !start_tick; ++t) {
        if (f.step(0).events & kStepRechargeStart) start_tick = f.tick - 1;
    }
    REQUIRE(start_tick != 0);
    // ... and adds one fuel after 0.5 s + 1/16 s (36 ticks), then one every 4 ticks.
    while (f.tick <= start_tick + 36) f.step(0);
    CHECK(f.fuel() == 7);
    // A press while refilling cancels the refill and casts.
    const SpellStepResult r = f.step(kButtonCast);
    CHECK(r.shot_count == 1);
    CHECK((r.events & kStepRechargeCancel) != 0);
    CHECK(f.fuel() == 6);
}

TEST_CASE("arsenal: a channel's server side: one ChannelStart, no Cast per tick, ChannelStop, the effect bit") {
    World t;
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    t.give(caster, "hellfire_censer");
    const EntityHandle h = t.w->player_handle(caster);
    u32 starts = 0, casts = 0;
    for (u32 i = 0; i < 20; ++i) {
        t.aim_tick(caster, Vec3(400, 0, 60), kButtonCast);
        starts += t.events(kSpellEvChannelStart);
        casts += t.events(kSpellEvCast);
        CHECK((t.w->entity(h)->effect_bits & kEfSpellChanneling) != 0);
        CHECK(t.events(kSpellEvChannelStop) == 0);
    }
    CHECK(starts == 1);
    CHECK(casts == 0);
    CHECK(t.w->player(caster)->spell.charges[t.w->player(caster)->held_index] == 80 - 5);
    t.aim_tick(caster, Vec3(400, 0, 60), 0);
    CHECK(t.events(kSpellEvChannelStop) == 1);
    CHECK((t.w->entity(h)->effect_bits & kEfSpellChanneling) == 0);
}

// ---- Stream ------------------------------------------------------------------------------------------

TEST_CASE("arsenal: a stream tick hits every character in its cone once: range, cone, line of sight, falloff") {
    World t;
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    const u32 near = t.add("near", Vec3(150, 0, 40));        // in the cone
    const u32 far = t.add("far", Vec3(330, 20, 40));         // in the cone, farther
    const u32 wide = t.add("wide", Vec3(200, 130, 40));      // outside the 9 degree cone
    const u32 out = t.add("out", Vec3(520, 0, 40));          // beyond 420 units
    const u32 hidden = t.add("hidden", Vec3(380, -55, 40));  // in the cone, behind the slab
    t.give(caster, "hellfire_censer");
    const CastDef& cd = t.cast("hellfire_censer", 0);
    const u32 rewinds = t.sw->stats.rewinds;
    const f32 before[6] = {t.health(caster), t.health(near), t.health(far),
                           t.health(wide),   t.health(out),  t.health(hidden)};
    t.aim_tick(caster, Vec3(400, 0, 60), kButtonCast);  // one tick, then let go
    t.aim_tick(caster, Vec3(400, 0, 60), 0);
    const f32 lost_near = before[1] - t.health(near);
    const f32 lost_far = before[2] - t.health(far);
    // Once each (one tick's damage, linear falloff with the distance from the eye).
    CHECK(lost_near <= spell_stream_damage(cd, 150.0f - 32.0f));
    CHECK(lost_near >= spell_stream_damage(cd, 150.0f + 48.0f));
    CHECK(lost_far <= spell_stream_damage(cd, 330.0f - 32.0f));
    CHECK(lost_far >= spell_stream_damage(cd, 330.0f + 48.0f));
    CHECK(lost_far < lost_near);
    CHECK(t.health(caster) == before[0]);
    CHECK(t.health(wide) == before[3]);
    CHECK(t.health(out) == before[4]);
    CHECK(t.health(hidden) == before[5]);
    // Burn on hit; the human caster's stream was lag compensated.
    CHECK(status_active(t.w->player(near)->status_end_tick, kStatusBurn, t.w->tick()));
    CHECK(t.sw->stats.rewinds > rewinds);
}

// ---- Beam and chain ----------------------------------------------------------------------------------

TEST_CASE("arsenal: a beam ticks while held; its chain jumps to the nearest enemy in sight, for half the damage") {
    World t;
    const u32 caster = t.add("caster", Vec3(0, 0, 40), kTeamCovenant);
    const u32 a = t.add("a", Vec3(500, 0, 40), kTeamWardens);              // the beam's target
    const u32 b = t.add("b", Vec3(500, -150, 40), kTeamWardens);           // the nearest enemy in sight
    const u32 c = t.add("c", Vec3(500, -200, 40), kTeamWardens);           // farther: one jump only
    const u32 walled = t.add("walled", Vec3(500, 100, 40), kTeamWardens);  // nearer, behind the slab
    const u32 mate = t.add("mate", Vec3(440, -100, 40), kTeamCovenant);    // nearer, the caster's team
    t.give(caster, "chain_lightning_tome");
    const f32 h_a = t.health(a), h_b = t.health(b), h_c = t.health(c), h_w = t.health(walled), h_m = t.health(mate);
    f32 raw_a = 0.0f;
    u32 beam_ticks = 0;
    bool mate_arc = false;
    for (u32 i = 0; i < 16; ++i) {
        t.aim_tick(caster, eye_level(Vec3(500, 0, 40)) - Vec3(0, 0, 8), kButtonCast);
        if (const GameEvent* ev = t.impact_on(a)) {
            raw_a += ev->fparam / hit_group_multiplier(static_cast<u8>(ev->iparam), 1.5f);
            ++beam_ticks;
        }
        mate_arc = mate_arc || t.tracer_to(mate);
    }
    t.aim_tick(caster, Vec3(500, 0, 60), 0);
    CHECK(beam_ticks == 4);  // 16 ticks at 16 ticks per second
    CHECK(raw_a == doctest::Approx(4.0f * 5.5f));
    CHECK(h_a - t.health(a) > 0.0f);
    CHECK(h_b - t.health(b) == doctest::Approx(raw_a * 0.5f));
    CHECK(t.health(c) == h_c);
    CHECK(t.health(walled) == h_w);
    CHECK(t.health(mate) == h_m);
    CHECK_FALSE(mate_arc);
}

TEST_CASE("arsenal: a Thunder Rod bolt chains once to the nearest other character within its radius") {
    World t;
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    const u32 a = t.add("a", Vec3(500, 0, 40));
    const u32 b = t.add("b", Vec3(500, -180, 40));
    const u32 c = t.add("c", Vec3(500, -260, 40));  // beyond 220 of a
    t.give(caster, "thunder_rod");
    const f32 h_b = t.health(b), h_c = t.health(c);
    t.aim_tick(caster, Vec3(500, 0, 50), kButtonCast);
    const GameEvent* ev = t.impact_on(a);
    REQUIRE(ev);
    const f32 raw_a = ev->fparam / hit_group_multiplier(static_cast<u8>(ev->iparam), 4.0f);
    CHECK(t.events(kSpellEvTracer) == 2);  // the bolt and one arc
    CHECK(h_b - t.health(b) == doctest::Approx(raw_a * 0.5f));
    CHECK(t.health(c) == h_c);
}

// ---- Aura ----------------------------------------------------------------------------------------

TEST_CASE("arsenal: Ball Lightning passes through characters and arcs to enemies near it, never its own team") {
    World t;
    const u32 caster = t.add("caster", Vec3(-600, 0, 40), kTeamCovenant);
    const u32 enemy = t.add("enemy", Vec3(-200, 60, 40), kTeamWardens);
    const u32 mate = t.add("mate", Vec3(-200, -100, 40), kTeamCovenant);
    t.add("blocker", Vec3(0, 0, 40), kTeamWardens);  // in the path
    t.give(caster, "stormcaller_staff");
    const CastDef& ball = t.cast("stormcaller_staff", 1);
    const f32 h_enemy = t.health(enemy), h_mate = t.health(mate);
    t.aim_tick(caster, Vec3(1000, 0, 64), kButtonAlt);
    REQUIRE(t.events(kSpellEvProjectile) == 1);
    u32 arcs_to_enemy = 0, explosions = 0;
    bool mate_arc = false, past_blocker = false;
    for (u32 i = 0; i < 64 * 3 && !explosions; ++i) {
        t.aim_tick(caster, Vec3(1000, 0, 64), 0);
        arcs_to_enemy += t.tracer_to(enemy) ? 1u : 0u;
        mate_arc = mate_arc || t.tracer_to(mate);
        explosions += t.events(kSpellEvExplosion);
        for (u32 e = 0; e < t.w->entities().high_water(); ++e) {
            if (t.w->projectiles().get(e) && t.w->entities().live(e) && t.w->entities().at(e).origin.x > 40.0f) {
                past_blocker = true;
            }
        }
    }
    CHECK(past_blocker);     // pass_through: the character in the path did not stop it
    CHECK(explosions == 1);  // it burst at the far wall
    CHECK(arcs_to_enemy >= 1);
    CHECK(h_enemy - t.health(enemy) == doctest::Approx(ball.aura.damage * static_cast<f32>(arcs_to_enemy)));
    CHECK_FALSE(mate_arc);
    CHECK(t.health(mate) == h_mate);
}

// ---- Ricochet ------------------------------------------------------------------------------------

TEST_CASE("arsenal: a Prism Bolt reflects off the world, bounces twice, then impacts") {
    World t;
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    t.give(caster, "prism_wand");
    t.aim_tick(caster, Vec3(1000, 0, 64), kButtonCast);
    u32 proj = 0;
    for (u32 e = 0; e < t.w->entities().high_water(); ++e) {
        if (t.w->projectiles().get(e) && t.w->entities().live(e)) proj = e;
    }
    REQUIRE(proj);
    u32 max_bounces = 0;
    f32 last_vx = 1.0f;
    u32 sign_changes = 0;
    for (u32 i = 0; i < 64 * 2 && t.w->entities().live(proj); ++i) {
        t.aim_tick(caster, Vec3(1000, 0, 64), 0);
        if (!t.w->entities().live(proj) || !t.w->projectiles().get(proj)) break;
        const ProjectileComponent& pc = *t.w->projectiles().get(proj);
        max_bounces = grim::max(max_bounces, pc.user[kProjectileBounces]);
        const f32 vx = t.w->entities().at(proj).velocity.x;
        if ((vx > 0.0f) != (last_vx > 0.0f)) ++sign_changes;
        last_vx = vx;
        if (pc.user[kProjectileBounces] == 1) CHECK(pc.direct_damage == doctest::Approx(34.0f * 0.8f));
    }
    CHECK(max_bounces == 2);
    CHECK(sign_changes == 2);
    const bool alive = t.w->entities().live(proj) && t.w->projectiles().get(proj) != nullptr;
    CHECK_FALSE(alive);  // gone at the third wall
}

TEST_CASE("arsenal: a ricochet mirrors the velocity about the wall; a character stops it with the bounced damage") {
    World t;
    const u32 caster = t.add("caster", Vec3(-400, -900, 40));
    // The bolt meets the +x wall (x = 1024) at 45 degrees and comes back towards the target.
    const u32 target = t.add("target", Vec3(824, 724, 40));
    t.give(caster, "prism_wand");
    const f32 before = t.health(target);
    const Vec3 eye = spell_eye(t.w->player(caster)->pm);
    t.aim_tick(caster, Vec3(1024, eye.y + 1424, eye.z - 8), kButtonCast);
    Vec3 v_before, v_after;
    bool bounced = false, hit = false;
    for (u32 i = 0; i < 64 && !hit; ++i) {
        t.aim_tick(caster, Vec3(1024, 0, 64), 0);
        for (u32 e = 0; e < t.w->entities().high_water(); ++e) {
            const ProjectileComponent* pc = t.w->projectiles().get(e);
            if (!pc || !t.w->entities().live(e)) continue;
            if (pc->user[kProjectileBounces] == 0) v_before = t.w->entities().at(e).velocity;
            if (pc->user[kProjectileBounces] == 1 && !bounced) {
                bounced = true;
                v_after = t.w->entities().at(e).velocity;
            }
        }
        if (const GameEvent* ev = t.impact_on(target)) {
            hit = true;
            CHECK(before - t.health(target) ==
                  doctest::Approx(34.0f * 0.8f * hit_group_multiplier(static_cast<u8>(ev->iparam), 2.5f)));
        }
    }
    REQUIRE(bounced);
    CHECK(v_after.x == doctest::Approx(-v_before.x));
    CHECK(v_after.y == doctest::Approx(v_before.y));
    CHECK(v_after.z == doctest::Approx(v_before.z));
    CHECK(hit);
}

// ---- Field on impact, Chill ----------------------------------------------------------------------

TEST_CASE("arsenal: the Flame Carpet leaves a fire field where it lands and spends 24 fuel") {
    World t;
    const u32 caster = t.add("caster", Vec3(0, 0, 40));
    t.give(caster, "hellfire_censer");
    const u32 idx = t.w->player(caster)->held_index;
    t.aim_tick(caster, Vec3(300, 0, 0), kButtonAlt);
    CHECK(t.w->player(caster)->spell.charges[idx] == 80 - 24);
    bool field = false;
    for (u32 i = 0; i < 64 * 3 && !field; ++i) {
        t.aim_tick(caster, Vec3(300, 0, 0), 0);
        for (const FieldState& f : t.sw->fields) field = field || (f.entity.valid() && (f.tag & kFieldTagFire));
    }
    REQUIRE(field);
    for (const FieldState& f : t.sw->fields) {
        if (!f.entity.valid()) continue;
        CHECK(f.radius == doctest::Approx(110.0f));
        CHECK(f.dps == doctest::Approx(28.0f));
        CHECK(f.owner == t.w->player_handle(caster));
        CHECK(grim::abs(f.center.z) < 1.0f);
    }
}

TEST_CASE("arsenal: a Chill on a Chilled character deepens to Rime for 1 s; the slows do not multiply") {
    u32 ends[kStatusCount] = {};
    status_apply(ends, kStatusChill, 100, 1.5f);
    CHECK_FALSE(status_active(ends, kStatusRime, 100));
    CHECK(status_speed_scale(ends, 100) == doctest::Approx(0.8f));
    status_apply(ends, kStatusChill, 110, 1.5f);
    CHECK(status_active(ends, kStatusRime, 110));
    CHECK(ends[kStatusRime] == 110 + 64);
    CHECK(status_speed_scale(ends, 110) == doctest::Approx(0.55f));
    CHECK(status_speed_scale(ends, 110 + 64) == doctest::Approx(0.8f));
    // A Chill after the last one ran out starts again without Rime.
    u32 fresh[kStatusCount] = {};
    status_apply(fresh, kStatusChill, 100, 0.5f);
    status_apply(fresh, kStatusChill, 200, 0.5f);
    CHECK_FALSE(status_active(fresh, kStatusRime, 200));

    // On the server the deepening sends its own Status event.
    World t;
    const u32 v = t.add("victim", Vec3(200, 0, 40));
    const ItemSpellDef& frost = *t.sw->spells.item(static_cast<u32>(t.w->items().find_id("frostshard_staff")));
    combat_apply_status(*t.sw, t.w->player_handle(v), kNullEntity, frost, kStatusChill, 1.5f, 0.0f);
    combat_apply_status(*t.sw, t.w->player_handle(v), kNullEntity, frost, kStatusChill, 1.5f, 0.0f);
    u32 rime = 0;
    for (const GameEvent& e : t.w->events()) {
        rime +=
            (e.type == GameEventType::Spell && (e.flags & kSpellEvKindMask) == kSpellEvStatus && e.id == kStatusRime)
                ? 1u
                : 0u;
    }
    CHECK(rime == 1);
}

// ---- Accuracy (D-14 spread table on the new casts) ---------------------------------------------------

TEST_CASE("arsenal: beam ticks and the new projectiles take the movement-state spread and the first-cast rule") {
    const std::string defs = grim_test::read_source_text("content/defs/items.gdf");
    ItemTable items;
    REQUIRE(items.load_gdf(defs, "items.gdf").ok());
    auto spells = std::make_unique<SpellTable>();
    REQUIRE(spells->load_gdf(defs, "items.gdf", items).ok());
    const MoveVars vars = move_vars_default();
    for (const char* name : {"chain_lightning_tome", "prism_wand"}) {
        INFO(name);
        SpellCaster c;
        c.pm = pmove_spawn_state(Vec3(0, 0, 36.03125f));
        c.pm.flags |= kPmOnGround;
        c.inventory_count = 1;
        c.inventory[0] = static_cast<u16>(items.find_id(name));
        c.held_index = 0;
        c.item_speed = items.at(c.inventory[0]).move_speed;
        const CastDef& cd = spells->item(c.inventory[0])->cast[0];
        auto first_shot = [&](Vec3 velocity) {
            c.pm.velocity = velocity;
            PlayerSpellState st;
            spell_state_reset(*spells, c.inventory, 1, 0, st);
            SpellStepResult r;
            for (u32 t = 0; t < 30; ++t) {
                UserCmd cmd{};
                cmd.command_number = t + 1;
                cmd.buttons = t == 29 ? kButtonCast : 0;
                SpellStepParams p{spells.get(), &vars, 77, 1000 + t};
                spell_step(p, c, cmd, st, &r);
            }
            REQUIRE(r.shot_count == 1);
            return r.shots[0];
        };
        const SpellShot stand = first_shot(Vec3());
        CHECK(stand.first_cast);
        CHECK(stand.spread == doctest::Approx(cd.first_cast_spread));
        const SpellShot run = first_shot(Vec3(c.item_speed, 0, 0));
        CHECK(run.move_state == SpellMoveState::Run);
        CHECK_FALSE(run.first_cast);
        CHECK(run.spread == doctest::Approx(cd.spread.deg[static_cast<u32>(SpellMoveState::Run)]));
        CHECK(run.spread > stand.spread + 1.0f);
        CHECK(grim::dot(run.dir, run.aim) < 0.99999f);  // sprayed off the aim
    }
}
