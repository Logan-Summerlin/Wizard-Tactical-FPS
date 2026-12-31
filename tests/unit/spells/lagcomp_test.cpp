// Lag compensation: the hit box history, the target time and its cap, rewind and restore, and a bolt at what the client
// saw 8 ticks ago.
#include <doctest.h>

#include <memory>

#include "engine/core/cvar.h"
#include "game/server/sv_lagcomp.h"
#include "game/shared/spell_trace.h"
#include "spell_test_util.h"

using namespace game;
using doctest::Approx;
using stest::Vec3;

namespace {

const u32 kWalker = EntityHandle::make(40, 3).value;

// Entity 40 walks +X at 4 u/tick (x = 4 t, yaw = t); entity 7 stands still at y = 200.
void fill_history(LagCompHistory& h, u32 first, u32 last) {
    for (u32 t = first; t <= last; ++t) {
        LagCompRecord r[2];
        r[0].entity = 7;
        r[0].handle = EntityHandle::make(7, 1).value;
        r[0].feet = Vec3(0, 200, 0);
        r[0].alive = 1;
        r[1].entity = 40;
        r[1].handle = kWalker;
        r[1].feet = Vec3(4.0f * static_cast<f32>(t), 0, 0);
        r[1].yaw = static_cast<f32>(t % 360);
        r[1].alive = 1;
        h.record(t, r, 2);
    }
}

// A trace world with only the rewound characters (no brushes).
class RewoundWorld final : public SpellTraceWorld {
public:
    explicit RewoundWorld(const LagCompensator& lc) : lc_(lc) {}
    grim::TraceResult trace_brushes(Vec3, Vec3 end, Vec3, Vec3, u32) const override {
        grim::TraceResult r;
        r.end_pos = end;
        return r;
    }
    u32 point_contents(Vec3) const override { return 0; }
    u32 character_count() const override { return lc_.count(); }
    const CharacterHitboxSet& character_boxes(u32 i) const override { return lc_.boxes(i); }
    u32 character_entity(u32 i) const override { return lc_.entity(i); }

private:
    const LagCompensator& lc_;
};

}  // namespace

TEST_CASE("lag compensation: the history keeps one second and interpolates") {
    const auto h = std::make_unique<LagCompHistory>();
    fill_history(*h, 1000, 1100);
    CHECK(h->frame_count() == kLagCompHistoryTicks);
    CHECK(h->newest_tick() == 1100);
    CHECK(h->oldest_tick() == 1100 - kLagCompHistoryTicks + 1);
    CHECK_FALSE(h->frame_at(1036));
    REQUIRE(h->frame_at(1037));
    CHECK(h->frame_at(1037)->count == 2);
    LagCompRecord r;
    REQUIRE(h->sample(40, kWalker, 1050.25f, &r));
    CHECK(r.feet.x == Approx(4.0f * 1050.25f));
    CHECK(r.yaw == Approx(1050.25f - 2.0f * 360.0f));
    CHECK_FALSE(h->sample(40, kWalker, 1030.0f, &r));                          // older than one second
    CHECK_FALSE(h->sample(40, kWalker, 1100.5f, &r));                          // in the future
    CHECK_FALSE(h->sample(40, EntityHandle::make(40, 4).value, 1050.0f, &r));  // another generation
    CHECK_FALSE(h->sample(41, kWalker, 1050.0f, &r));
    // A teleport between two frames snaps to the nearer frame.
    r.feet = Vec3(5000, 0, 0);
    h->record(1101, &r, 1);
    REQUIRE(h->sample(40, kWalker, 1100.25f, &r));
    CHECK(r.feet.x == Approx(4400.0f));
    REQUIRE(h->sample(40, kWalker, 1100.75f, &r));
    CHECK(r.feet.x == Approx(5000.0f));
    // Time going backwards (a map restart) resets the history.
    fill_history(*h, 5, 5);
    CHECK(h->frame_count() == 1);
}

TEST_CASE("lag compensation: target time = what the player saw + fire fraction, capped by sv_maxunlag") {
    auto target = [&](f64 view_time, f32 max_unlag, u32 fraction) {
        UserCmd c{};
        usercmd_set_view_time(c, view_time);
        CHECK(usercmd_view_time(c) == Approx(view_time));
        return LagCompensator::target_time(c, 1000, max_unlag, 1000 * 256 + fraction);
    };
    CHECK(target(998.25, 0.2f, 0) == Approx(998.25));
    CHECK(target(998.25, 0.2f, 64) == Approx(998.5));
    CHECK(target(900.0, 0.2f, 0) == Approx(1000.0 - 12.8));  // 100 ticks of latency: capped at 0.2 s
    CHECK(target(900.0, 0.0f, 0) == Approx(1000.0));
    CHECK(target(1010.0, 0.2f, 0) == Approx(1000.0));  // a command from the future is not rewound
}

TEST_CASE("lag compensation: rewind builds the past hit boxes, restore drops them") {
    const auto h = std::make_unique<LagCompHistory>();
    const auto lc = std::make_unique<LagCompensator>();
    CharacterHitboxModel model;
    model.load_builtin();
    fill_history(*h, 1000, 1063);
    const RewoundWorld open(*lc);  // no brushes: nobody is in cover
    const LagCompCover cover{&open, Vec3(0, 0, 64), 1057.0};
    CHECK_FALSE(lc->rewind(*h, model, 1063.0f, 99, cover));  // the present
    CHECK_FALSE(lc->active());
    REQUIRE(lc->rewind(*h, model, 1040.5f, 7, cover));  // entity 7 is the shooter: left out
    CHECK(lc->covered() == 0);
    CHECK(lc->active());
    REQUIRE(lc->count() == 1);
    CHECK(lc->entity(0) == 40);
    CharacterHitboxSet expected;
    model.place(HitboxPose::Idle, Vec3(4.0f * 1040.5f, 0, 0), 1040.5f - 720.0f, expected);
    const CharacterHitboxSet& got = lc->boxes(0);
    REQUIRE(got.count == expected.count);
    for (u32 i = 0; i < got.count; ++i) CHECK(grim::length(got.boxes[i].center - expected.boxes[i].center) < 1e-3f);
    // A bolt at the rewound head hits it; the live head is 90 u away.
    const RewoundWorld tw(*lc);
    const Vec3 head = expected.boxes[0].center, across(0, 500, 0);
    const SpellHit hit = spell_trace(tw, head - across, head + across, 0.0f, grim::gbsp::kMaskShot, 7);
    REQUIRE(hit.hit);
    CHECK(hit.entity == 40);
    CHECK(hit.hit_group == kHitHead);
    lc->restore();
    CHECK_FALSE(lc->active());
    CHECK_FALSE(spell_trace(tw, head - across, head + across, 0.0f, grim::gbsp::kMaskShot, 7).hit);
}

TEST_CASE("lag compensation: a bolt at what the client saw 8 ticks ago hits a strafing dummy, unless sv_unlag is 0") {
    constexpr u32 kLag = 8;
    stest::MapBuilder b;
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 512));
    b.spawn(Vec3(-500, 0, 40));
    b.entity("info_target_dummy", "origin 0 0 40; angle 180; spawnflags 1; health 100000");  // strafes +-64 u in 4 s
    grim::Cvar* unlag = grim::cvar_find("sv_unlag");
    REQUIRE(unlag);
    for (const int on : {1, 0}) {
        CAPTURE(on);
        unlag->set_i(on);
        stest::Sim t(b.build());
        const u32 shooter = t.add("shooter", Vec3(-500, 0, 40));
        t.give(shooter, "stormcaller_staff");
        const u32 dummy = stest::find_entity(*t.w, "info_target_dummy");
        t.run((250 + 30 - t.w->tick() % 256) % 256);  // it crosses the middle, at its fastest
        LagCompRecord rec;
        REQUIRE(t.sw->history.sample(dummy, t.w->entities().handle_of(dummy).value,
                                     static_cast<f32>(t.w->tick() - kLag), &rec));
        CharacterHitboxSet then, now;
        t.sw->hitboxes->place(static_cast<HitboxPose>(rec.pose), rec.feet, rec.yaw, then);
        REQUIRE(ServerSpellTraceWorld::live_boxes(*t.w, *t.sw->hitboxes, dummy, now));
        CHECK(grim::length(now.boxes[0].center - then.boxes[0].center) > 8.0f);  // moved more than a head
        t.look_at(shooter, then.boxes[0].center);
        t.view_lag[shooter] = kLag;
        t.tap(shooter, kButtonCast);
        bool headshot = false;
        for (const GameEvent& e : t.w->events()) {
            headshot |= e.type == GameEventType::DamageTaken && (e.iparam & 0xFF) == kHitHead;
        }
        CHECK(headshot == (on != 0));
        CHECK(t.sw->stats.rewinds == (on ? 1u : 0u));
    }
    unlag->reset();
}

TEST_CASE("lag compensation: who went behind a wall more than sv_maxunlag_cover ago is not hit where they were") {
    constexpr u32 kLag = 14;  // the shooter sees the world of 0.22 s ago
    stest::MapBuilder b;
    b.room(Vec3(-1024, -1024, 0), Vec3(1024, 1024, 256));
    b.world_box(Vec3(0, 0, 0), Vec3(32, 600, 256));
    b.spawn(Vec3(-300, -100, 40));
    b.spawn(Vec3(200, -300, 40));
    grim::Cvar* cover = grim::cvar_find("sv_maxunlag_cover");
    REQUIRE(cover);
    struct Case {
        u32 hidden_ticks;  // how long the target has been behind the wall
        const char* limit;
        bool hit;
    };
    for (const Case& c : {Case{0, "0.1", true}, Case{4, "0.1", true}, Case{9, "0.1", false}, Case{9, "0.25", true},
                          Case{4, "0", false}}) {
        CAPTURE(c.hidden_ticks);
        CAPTURE(std::string(c.limit));
        cover->set(c.limit);
        stest::Sim t(b.build());
        const u32 shooter = t.add("shooter", Vec3(-300, -100, 40));
        const u32 target = t.add("target", Vec3(200, -300, 40));
        t.give(shooter, "stormcaller_staff");
        t.give(target, "dagger");
        t.cmds[target] = gtest::cmd(90.0f, 0.0f, 127);
        const u32 entity = GameWorld::player_entity_index(target);
        const auto in_view = [&] {
            CharacterHitboxSet set;
            REQUIRE(ServerSpellTraceWorld::live_boxes(*t.w, *t.sw->hitboxes, entity, set));
            for (u32 i = 0; i < set.count; ++i) {
                if (!t.w->collision()
                         .trace(t.eye(shooter), set.boxes[i].center, Vec3(), Vec3(), grim::gbsp::kMaskShot)
                         .hit())
                    return true;
            }
            return false;
        };
        for (u32 i = 0; i < 200 && in_view(); ++i) t.run();
        REQUIRE_FALSE(in_view());
        if (c.hidden_ticks) t.run(c.hidden_ticks);
        LagCompRecord rec;
        REQUIRE(t.sw->history.sample(entity, t.w->entities().handle_of(entity).value,
                                     static_cast<f64>(t.w->tick() - kLag), &rec));
        CharacterHitboxSet then;
        t.sw->hitboxes->place(static_cast<HitboxPose>(rec.pose), rec.feet, rec.yaw, then);
        const f32 before = t.health(target);
        t.look_at(shooter, then.boxes[0].center);
        t.view_lag[shooter] = kLag;
        t.run();
        t.look_at(shooter, then.boxes[0].center, kButtonCast);
        t.view_lag[shooter] = kLag + 1;  // the same moment
        t.run();
        CHECK((t.health(target) < before) == c.hit);
    }
    cover->reset();
}

TEST_CASE("lag compensation: the history holds the pose of a crouched and of a dead player as traces see them") {
    stest::MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    b.spawn(Vec3(-300, 0, 40));
    stest::Sim t(b.build());
    const u32 standing = t.add("standing", Vec3(-200, 0, 40));
    const u32 crouched = t.add("crouched", Vec3(0, 0, 40));
    const u32 dead = t.add("dead", Vec3(200, 0, 40));
    t.cmds[crouched].buttons |= kButtonDuck;
    t.run(64);
    REQUIRE(t.w->kill_player(dead));
    t.run(1);
    for (const u32 slot : {standing, crouched, dead}) {
        CAPTURE(slot);
        const u32 entity = GameWorld::player_entity_index(slot);
        LagCompRecord rec;
        REQUIRE(t.sw->history.sample(entity, t.w->entities().handle_of(entity).value,
                                     static_cast<f64>(t.sw->history.newest_tick()), &rec));
        CHECK((rec.alive != 0) == (slot != dead));
        CHECK((rec.pose == static_cast<u8>(HitboxPose::Crouch)) == (slot == crouched));
        CharacterHitboxSet live, recorded;
        CHECK(ServerSpellTraceWorld::live_boxes(*t.w, *t.sw->hitboxes, entity, live) == (slot != dead));
        if (slot == dead) continue;
        t.sw->hitboxes->place(static_cast<HitboxPose>(rec.pose), rec.feet, rec.yaw, recorded);
        REQUIRE(recorded.count == live.count);
        for (u32 i = 0; i < live.count; ++i) CHECK(recorded.boxes[i].center == live.boxes[i].center);
    }
}
