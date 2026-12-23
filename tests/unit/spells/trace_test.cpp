// Spell traces against brushes and hit boxes: wall penetration, projectile sweeps, hit box placement and poses.
#include <doctest.h>

#include <memory>

#include "engine/collision/collision_builder.h"
#include "game/shared/spell_trace.h"

using namespace game;
using grim::Vec3;

namespace {

constexpr u32 kCharacter = 40;

// A floor, a wall of surface `surface` at x = 100 and one idle character at x = 400 that faces -X.
class TestWorld final : public SpellTraceWorld {
public:
    explicit TestWorld(f32 wall_thickness, u8 surface = 0) : surface_(surface) {
        grim::CollisionBuilder b;
        b.add_box(Vec3(-4096, -4096, -64), Vec3(4096, 4096, 0));
        if (wall_thickness > 0.0f) b.add_box(Vec3(100, -256, 0), Vec3(100 + wall_thickness, 256, 256));
        REQUIRE(col_.build(b.data()).ok());
        CharacterHitboxModel model;
        model.load_builtin();
        model.place(HitboxPose::Idle, Vec3(400, 0, 0), 180.0f, set_);
    }
    grim::TraceResult trace_brushes(Vec3 s, Vec3 e, Vec3 mins, Vec3 maxs, u32 mask) const override {
        return col_.trace(s, e, mins, maxs, mask);
    }
    u32 point_contents(Vec3 p) const override { return col_.point_contents(p); }
    u8 brush_surface(i32) const override { return surface_; }
    u32 character_count() const override { return 1; }
    const CharacterHitboxSet& character_boxes(u32) const override { return set_; }
    u32 character_entity(u32) const override { return kCharacter; }

private:
    grim::CollisionWorld col_;
    CharacterHitboxSet set_;
    u8 surface_;
};

HitscanResult bolt(const TestWorld& w, u8 penetration, u32 shooter = kNoEntity) {
    CastDef c;
    c.defined = true;
    c.delivery = CastDelivery::Hitscan;
    c.damage = 36.0f;
    c.penetration = penetration;
    c.range = 8192.0f;
    PenetrationTable pen;
    pen.load_builtin();
    HitscanResult r;
    hitscan_resolve(w, c, Vec3(0, 0, 60), Vec3(1, 0, 0), shooter, pen, false, &r);
    return r;
}

}  // namespace

TEST_CASE("hitscan penetration: power against resistance per 8 units, damage in proportion") {
    constexpr u8 kStone = 1, kWood = 2, kMetal = 3;  // resistance 4, 1, 2
    struct Case {
        f32 thickness;
        u8 surface, power;
        f32 scale;  // of the damage behind the wall; 0: the wall stops the bolt
    };
    const Case cases[] = {
        {8.0f, kWood, 2, 0.5f},  {4.0f, kWood, 2, 0.75f}, {16.0f, kWood, 2, 0.0f}, {2.0f, kStone, 2, 0.5f},
        {4.0f, kStone, 2, 0.0f}, {4.0f, kMetal, 2, 0.5f}, {1.0f, kWood, 0, 0.0f},
    };
    for (const Case& c : cases) {
        CAPTURE(c.thickness);
        CAPTURE(int(c.surface));
        const TestWorld w(c.thickness, c.surface);
        const HitscanResult r = bolt(w, c.power);
        REQUIRE(r.count == (c.scale > 0.0f ? 2u : 1u));
        CHECK_FALSE(r.impacts[0].character);
        CHECK(r.impacts[0].point.x == doctest::Approx(100.0f).epsilon(1e-3));
        CHECK(r.impacts[0].penetrated == (c.scale > 0.0f));
        CHECK(r.hit_character == (c.scale > 0.0f));
        if (c.scale == 0.0f) continue;
        CHECK(r.penetrated);
        CHECK(r.impacts[0].thickness == doctest::Approx(c.thickness).epsilon(0.01));
        CHECK(r.impacts[1].entity == kCharacter);
        CHECK(r.impacts[1].damage_scale == doctest::Approx(c.scale).epsilon(0.01));
        CHECK(r.impacts[1].distance == doctest::Approx(r.impacts[1].point.x).epsilon(1e-3));  // includes the wall
    }
    // No wall: straight into the character; the shooter itself is ignored.
    const TestWorld open(0.0f);
    const HitscanResult r = bolt(open, 2);
    REQUIRE(r.count == 1);
    CHECK(r.impacts[0].character);
    CHECK(r.impacts[0].damage_scale == 1.0f);
    CHECK_FALSE(bolt(open, 2, kCharacter).hit_character);
}

TEST_CASE("spell trace: a projectile's box against brushes and grown hit boxes") {
    const TestWorld w(0.0f);
    const Vec3 chest = w.character_boxes(0).boxes[1].center;
    const SpellHit ray = spell_trace(w, chest - Vec3(300, 0, 0), chest, 0.0f, kSpellTraceMask, kNoEntity);
    const SpellHit fat = spell_trace(w, chest - Vec3(300, 0, 0), chest, 8.0f, kSpellTraceMask, kNoEntity);
    REQUIRE(ray.hit);
    REQUIRE(fat.hit);
    CHECK(ray.character);
    CHECK(fat.character);
    CHECK(ray.end.x - fat.end.x >= 7.9f);  // an arm in front may be hit even earlier
    const SpellHit down = spell_trace(w, Vec3(0, 0, 100), Vec3(0, 0, -100), 8.0f, kSpellTraceMask, kNoEntity);
    REQUIRE(down.hit);
    CHECK_FALSE(down.character);
    CHECK(down.end.z == doctest::Approx(8.0f + grim::kDistEpsilon).epsilon(1e-4));
    CHECK(down.normal.z == doctest::Approx(1.0f));
}

TEST_CASE("hit boxes: placement turns with the yaw, crouching lowers the head, the pose comes from pmove") {
    CharacterHitboxModel m;
    m.load_builtin();
    CHECK(m.count() == 16);
    CHECK_FALSE(m.from_model());
    CharacterHitboxSet a, b, c;
    m.place(HitboxPose::Idle, Vec3(), 0.0f, a);
    m.place(HitboxPose::Idle, Vec3(100, 50, 10), 90.0f, b);
    for (u32 i = 0; i < a.count; ++i) {
        const Vec3 p = a.boxes[i].center;
        CHECK(grim::length(b.boxes[i].center - Vec3(100.0f - p.y, 50.0f + p.x, 10.0f + p.z)) < 1e-3f);
        CHECK(a.groups[i] == b.groups[i]);
    }
    CHECK(a.groups[0] == kHitHead);
    CHECK(a.boxes[0].center.z > 60.0f);
    m.place(HitboxPose::Crouch, Vec3(), 0.0f, c);
    CHECK(c.boxes[0].center.z < 40.0f);
    CHECK(a.maxs.z == doctest::Approx(71.7f).epsilon(0.01));
    CHECK(a.mins.z > -0.5f);
    HitboxHit hit;
    REQUIRE(trace_hitbox_set(Vec3(-200, 0, a.boxes[0].center.z), Vec3(200, 0, a.boxes[0].center.z), a, 0.0f, &hit));
    CHECK(hit.group == kHitHead);
    CHECK(hit.normal.x == doctest::Approx(-1.0f).epsilon(0.02));
    CHECK_FALSE(trace_hitbox_set(Vec3(-200, 40, 60), Vec3(200, 40, 60), a, 0.0f, &hit));
    CHECK(trace_hitbox_set(Vec3(-200, 40, 60), Vec3(200, 40, 60), a, 40.0f, &hit));  // grown boxes

    struct PoseCase {
        u32 flags;
        f32 speed, duck;
        HitboxPose pose;
    };
    for (const PoseCase& k :
         {PoseCase{kPmOnGround, 0.0f, 0.0f, HitboxPose::Idle}, PoseCase{kPmOnGround, 200.0f, 0.0f, HitboxPose::Run},
          PoseCase{0, 0.0f, 0.0f, HitboxPose::Run}, PoseCase{kPmOnGround | kPmDucked, 0.0f, 0.0f, HitboxPose::Crouch},
          PoseCase{kPmOnGround, 0.0f, 0.6f, HitboxPose::Crouch}}) {
        PmoveState pm = pmove_spawn_state(Vec3(0, 0, 36));
        pm.flags = k.flags;
        pm.velocity = Vec3(k.speed, 0, 0);
        pm.duck_amount = k.duck;
        CHECK(hitbox_pose_for_pmove(pm) == k.pose);
    }
}
