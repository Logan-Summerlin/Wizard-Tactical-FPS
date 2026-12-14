// Spell traces against brushes and hit boxes: wall penetration rules
// (PROJECT_PLAN 9.9), projectile sweeps, hit box posing.
#include <doctest.h>

#include "engine/collision/collision_builder.h"
#include "game/shared/spell_trace.h"

using namespace game;
using grim::Vec3;

namespace {

// Brushes from a CollisionBuilder; every brush has the surface `surface`; one character at `feet`.
class TestWorld final : public SpellTraceWorld {
public:
    grim::CollisionWorld col;
    CharacterHitboxModel model;
    CharacterHitboxSet set;
    u8 surface = 0;
    bool has_character = false;

    grim::TraceResult trace_brushes(Vec3 s, Vec3 e, Vec3 mins, Vec3 maxs, u32 mask) const override {
        return col.trace(s, e, mins, maxs, mask);
    }
    u32 point_contents(Vec3 p) const override { return col.point_contents(p); }
    u8 brush_surface(i32) const override { return surface; }
    u32 character_count() const override { return has_character ? 1u : 0u; }
    const CharacterHitboxSet& character_boxes(u32) const override { return set; }
    u32 character_entity(u32) const override { return 40; }
};

void build(TestWorld& w, f32 wall_thickness) {
    grim::CollisionBuilder b;
    b.add_box(Vec3(-4096, -4096, -64), Vec3(4096, 4096, 0));                 // floor
    if (wall_thickness > 0.0f) b.add_box(Vec3(100, -256, 0), Vec3(100 + wall_thickness, 256, 256));
    REQUIRE(w.col.build(b.data()).ok());
    w.model.load_builtin();
    w.model.place(HitboxPose::Idle, Vec3(400, 0, 0), 180.0f, w.set);
    w.has_character = true;
}

CastDef storm_cast() {
    CastDef c;
    c.defined = true;
    c.delivery = CastDelivery::Hitscan;
    c.damage = 36.0f;
    c.penetration = 2;
    c.range = 8192.0f;
    return c;
}

}  // namespace

TEST_CASE("hitscan penetration: power, resistance per 8 units, damage in proportion") {
    PenetrationTable pen;
    pen.load_builtin();  // 1 stone 4, 2 wood 1, 3 metal 2
    const Vec3 eye(0, 0, 60), dir(1, 0, 0);
    struct Case {
        f32 thickness;
        u8 surface;
        bool through;
        f32 scale;
    };
    const Case cases[] = {
        {8.0f, 2, true, 0.5f},    // wood 8 u: cost 1 of 2
        {4.0f, 2, true, 0.75f},   // wood 4 u: cost 0.5
        {16.0f, 2, false, 0.0f},  // wood 16 u: cost 2 = power -> stops
        {2.0f, 1, true, 0.5f},    // stone 2 u: cost 1
        {4.0f, 1, false, 0.0f},   // stone 4 u: cost 2 -> stops
        {4.0f, 3, true, 0.5f},    // metal 4 u: cost 1
    };
    for (const Case& c : cases) {
        INFO("thickness " << c.thickness << " surface " << int(c.surface));
        TestWorld* w = new TestWorld;
        build(*w, c.thickness);
        w->surface = c.surface;
        HitscanResult r;
        hitscan_resolve(*w, storm_cast(), eye, dir, kNoEntity, pen, false, &r);
        REQUIRE(r.count >= 1);
        CHECK_FALSE(r.impacts[0].character);
        CHECK(r.impacts[0].point.x == doctest::Approx(100.0f).epsilon(1e-3));
        CHECK(r.impacts[0].penetrated == c.through);
        if (c.through) {
            REQUIRE(r.count == 2);
            CHECK(r.impacts[0].thickness == doctest::Approx(c.thickness).epsilon(0.01));
            CHECK(r.impacts[1].character);
            CHECK(r.impacts[1].entity == 40u);
            CHECK(r.impacts[1].damage_scale == doctest::Approx(c.scale).epsilon(0.01));
            // Falloff distance includes the wall.
            CHECK(r.impacts[1].distance == doctest::Approx(r.impacts[1].point.x).epsilon(1e-3));
            CHECK(r.penetrated);
        } else {
            CHECK(r.count == 1);
            CHECK_FALSE(r.hit_character);
        }
        delete w;
    }
    // Projectiles and cones never penetrate (power 0): the wall stops a bolt with penetration 0.
    TestWorld* w = new TestWorld;
    build(*w, 1.0f);
    w->surface = 2;
    CastDef weak = storm_cast();
    weak.penetration = 0;
    HitscanResult r;
    hitscan_resolve(*w, weak, eye, dir, kNoEntity, pen, false, &r);
    CHECK(r.count == 1);
    CHECK_FALSE(r.hit_character);
    // No wall: straight into the character; the shooter itself is ignored.
    TestWorld* open = new TestWorld;
    build(*open, 0.0f);
    hitscan_resolve(*open, storm_cast(), eye, dir, kNoEntity, pen, false, &r);
    REQUIRE(r.count == 1);
    CHECK(r.impacts[0].character);
    CHECK(r.impacts[0].damage_scale == 1.0f);
    hitscan_resolve(*open, storm_cast(), eye, dir, 40, pen, false, &r);
    CHECK_FALSE(r.hit_character);
    delete open;
    delete w;
}

TEST_CASE("spell trace: projectile boxes vs brushes and grown hit boxes") {
    TestWorld* w = new TestWorld;
    build(*w, 0.0f);
    // A radius-8 box flying at chest height towards the character hits its grown boxes 8 u early.
    const Vec3 chest = w->set.boxes[1].center;
    const SpellHit ray = spell_trace(*w, chest - Vec3(300, 0, 0), chest, 0.0f, kSpellTraceMask, kNoEntity);
    const SpellHit fat = spell_trace(*w, chest - Vec3(300, 0, 0), chest, 8.0f, kSpellTraceMask, kNoEntity);
    REQUIRE(ray.hit);
    REQUIRE(fat.hit);
    CHECK(ray.character);
    CHECK(fat.character);
    CHECK(ray.end.x - fat.end.x >= 7.9f);  // grown by the radius (an arm in front may be hit even earlier)
    // Down into the floor: the box stops radius + 1/32 above it.
    const SpellHit down = spell_trace(*w, Vec3(0, 0, 100), Vec3(0, 0, -100), 8.0f, kSpellTraceMask, kNoEntity);
    REQUIRE(down.hit);
    CHECK_FALSE(down.character);
    CHECK(down.end.z == doctest::Approx(8.0f + grim::kDistEpsilon).epsilon(1e-4));
    CHECK(down.normal.z == doctest::Approx(1.0f));
    delete w;
}

TEST_CASE("hit boxes: placement rotates with yaw, crouching lowers the head, pose from pmove") {
    CharacterHitboxModel m;
    m.load_builtin();
    CHECK(m.count() == 16);
    CHECK_FALSE(m.from_model());
    CharacterHitboxSet a, b, c;
    m.place(HitboxPose::Idle, Vec3(0, 0, 0), 0.0f, a);
    m.place(HitboxPose::Idle, Vec3(100, 50, 10), 90.0f, b);
    for (u32 i = 0; i < a.count; ++i) {
        // Rotating by 90 degrees maps (x, y) to (-y, x).
        const Vec3 expect = Vec3(100.0f - a.boxes[i].center.y, 50.0f + a.boxes[i].center.x, 10.0f + a.boxes[i].center.z);
        CHECK(grim::length(b.boxes[i].center - expect) < 1e-3f);
        CHECK(a.groups[i] == b.groups[i]);
    }
    CHECK(a.groups[0] == kHitHead);
    CHECK(a.boxes[0].center.z > 60.0f);
    m.place(HitboxPose::Crouch, Vec3(0, 0, 0), 0.0f, c);
    CHECK(c.boxes[0].center.z < 40.0f);
    // Bounds contain every box; the standing character is about 72 u tall.
    CHECK(a.maxs.z == doctest::Approx(71.7f).epsilon(0.01));
    CHECK(a.mins.z > -0.5f);
    // A ray through the head from the front hits the head (index 0).
    HitboxHit hit;
    REQUIRE(trace_hitbox_set(Vec3(-200, 0, a.boxes[0].center.z), Vec3(200, 0, a.boxes[0].center.z), a, 0.0f, &hit));
    CHECK(hit.group == kHitHead);
    CHECK(hit.normal.x == doctest::Approx(-1.0f).epsilon(0.02));
    CHECK_FALSE(trace_hitbox_set(Vec3(-200, 40, 60), Vec3(200, 40, 60), a, 0.0f, &hit));
    CHECK(trace_hitbox_set(Vec3(-200, 40, 60), Vec3(200, 40, 60), a, 40.0f, &hit));  // grown boxes

    PmoveState pm = pmove_spawn_state(Vec3(0, 0, 36));
    pm.flags = kPmOnGround;
    CHECK(hitbox_pose_for_pmove(pm) == HitboxPose::Idle);
    pm.velocity = Vec3(200, 0, 0);
    CHECK(hitbox_pose_for_pmove(pm) == HitboxPose::Run);
    pm.flags = 0;
    pm.velocity = Vec3();
    CHECK(hitbox_pose_for_pmove(pm) == HitboxPose::Run);
    pm.flags = kPmOnGround | kPmDucked;
    CHECK(hitbox_pose_for_pmove(pm) == HitboxPose::Crouch);
    pm.flags = kPmOnGround;
    pm.duck_amount = 0.6f;
    CHECK(hitbox_pose_for_pmove(pm) == HitboxPose::Crouch);
    // The hash identifies the table (server and client must agree).
    CharacterHitboxModel m2;
    m2.load_builtin();
    CHECK(m.hash() == m2.hash());
}
