// Lag compensation: the hit box history ring, interpolation, target time
// clamping, rewind/restore with synthetic history, and a lag-compensated
// bolt against a strafing dummy in a world.
#include <doctest.h>

#include "engine/core/cvar.h"
#include "game/server/sv_lagcomp.h"
#include "game/shared/spell_trace.h"
#include "spell_test_util.h"

using namespace game;
using stest::Vec3;

namespace {

// A character (entity 40) walking +X at 4 u/tick from x = 0 (frame tick t: x = 4 t),
// and a second one (entity 7) standing still at y = 200.
void fill_history(LagCompHistory& h, u32 first, u32 last) {
    for (u32 t = first; t <= last; ++t) {
        LagCompRecord r[2];
        r[0].entity = 7;
        r[0].handle = EntityHandle::make(7, 1).value;
        r[0].feet = Vec3(0, 200, 0);
        r[0].yaw = 180.0f;
        r[0].alive = 1;
        r[1].entity = 40;
        r[1].handle = EntityHandle::make(40, 3).value;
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

TEST_CASE("lag compensation: history ring keeps one second and interpolates") {
    LagCompHistory* h = new LagCompHistory;
    fill_history(*h, 1000, 1100);
    CHECK(h->frame_count() == kLagCompHistoryTicks);
    CHECK(h->newest_tick() == 1100);
    CHECK(h->oldest_tick() == 1100 - kLagCompHistoryTicks + 1);
    CHECK(h->frame_at(1036) == nullptr);
    REQUIRE(h->frame_at(1037));
    CHECK(h->frame_at(1037)->count == 2);
    LagCompRecord r;
    const u32 handle = EntityHandle::make(40, 3).value;
    REQUIRE(h->sample(40, handle, 1050.25f, &r));
    CHECK(r.feet.x == doctest::Approx(4.0f * 1050.25f));
    CHECK(r.yaw == doctest::Approx(1050.25f - 2.0f * 360.0f));
    CHECK_FALSE(h->sample(40, handle, 1030.0f, &r));                           // older than one second
    CHECK_FALSE(h->sample(40, handle, 1100.5f, &r));                           // in the future
    CHECK_FALSE(h->sample(40, EntityHandle::make(40, 4).value, 1050.0f, &r));  // another generation
    CHECK_FALSE(h->sample(41, handle, 1050.0f, &r));
    // A teleport between two frames snaps to the nearer frame.
    LagCompRecord jump[1];
    jump[0] = r;
    jump[0].feet = Vec3(5000, 0, 0);
    jump[0].handle = handle;
    jump[0].entity = 40;
    jump[0].alive = 1;
    h->record(1101, jump, 1);
    REQUIRE(h->sample(40, handle, 1100.25f, &r));
    CHECK(r.feet.x == doctest::Approx(4400.0f));
    REQUIRE(h->sample(40, handle, 1100.75f, &r));
    CHECK(r.feet.x == doctest::Approx(5000.0f));
    // Time going backwards (map restart) resets the history.
    fill_history(*h, 5, 5);
    CHECK(h->frame_count() == 1);
    delete h;
}

TEST_CASE("lag compensation: target time = cmd.tick - interp + fire fraction, capped by sv_maxunlag") {
    UserCmd c{};
    c.tick = 1000;
    c.interp_ticks = 2;
    CHECK(LagCompensator::target_time(c, 1000, 0.2f, 1000 * 256 + 128) == doctest::Approx(998.5f));
    c.tick = 900;  // 100 ticks of latency: capped at 0.2 s = 12.8 ticks
    CHECK(LagCompensator::target_time(c, 1000, 0.2f, 1000 * 256) == doctest::Approx(1000.0f - 12.8f));
    CHECK(LagCompensator::target_time(c, 1000, 0.0f, 1000 * 256) == doctest::Approx(1000.0f));
    c.tick = 1010;  // a command from the future is not rewound
    c.interp_ticks = 0;
    CHECK(LagCompensator::target_time(c, 1000, 0.2f, 1000 * 256) == doctest::Approx(1000.0f));
}

TEST_CASE("lag compensation: rewind builds the past hit boxes, restore drops them") {
    LagCompHistory* h = new LagCompHistory;
    LagCompensator* lc = new LagCompensator;
    CharacterHitboxModel model;
    model.load_builtin();
    fill_history(*h, 1000, 1063);
    // The present (newest frame): no rewind.
    CHECK_FALSE(lc->rewind(*h, model, 1063.0f, 99));
    CHECK_FALSE(lc->active());
    // 1040.5: the walker stands at x = 4162 (feet), facing 1040.5 - 720 = 320.5 degrees.
    REQUIRE(lc->rewind(*h, model, 1040.5f, 7));  // entity 7 is the shooter: excluded
    CHECK(lc->active());
    REQUIRE(lc->count() == 1);
    CHECK(lc->entity(0) == 40);
    CharacterHitboxSet expected;
    model.place(HitboxPose::Idle, Vec3(4162.0f, 0, 0), 320.5f, expected);
    const CharacterHitboxSet& got = lc->boxes(0);
    REQUIRE(got.count == expected.count);
    for (u32 i = 0; i < got.count; ++i) CHECK(grim::length(got.boxes[i].center - expected.boxes[i].center) < 1e-3f);
    // A bolt aimed at the rewound head hits it; the live head (x = 4252) is 90 u away.
    RewoundWorld tw(*lc);
    const Vec3 head = expected.boxes[0].center;
    const SpellHit hit =
        spell_trace(tw, head + Vec3(0, -500, 0), head + Vec3(0, 500, 0), 0.0f, grim::gbsp::kMaskShot, 7);
    REQUIRE(hit.hit);
    CHECK(hit.character);
    CHECK(hit.entity == 40);
    CHECK(hit.hit_group == kHitHead);
    lc->restore();
    CHECK_FALSE(lc->active());
    CHECK(lc->count() == 0);
    CHECK_FALSE(spell_trace(tw, head + Vec3(0, -500, 0), head + Vec3(0, 500, 0), 0.0f, grim::gbsp::kMaskShot, 7).hit);
    delete lc;
    delete h;
}

TEST_CASE("lag compensation: a bolt fired at what the client saw 8 ticks ago hits a strafing dummy") {
    stest::SpellsOn on;
    stest::MapBuilder b;
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 512));
    b.spawn(Vec3(-500, 0, 40), 0.0f);
    // Strafing dummy (flag 1): +-64 u sideways over 4 s, up to 100 u/s.
    b.entity(stest::MapBuilder::kv("classname", "info_target_dummy") + stest::MapBuilder::kv("origin", "0 0 40") +
             stest::MapBuilder::kv("angle", "180") + stest::MapBuilder::kv("spawnflags", "1") +
             stest::MapBuilder::kv("health", "100000"));
    const auto map = b.build("unlag_test");
    for (int unlag = 1; unlag >= 0; --unlag) {
        auto w = stest::make_world(map);
        SpellWorld* sw = sv_spell_world(*w);
        REQUIRE(sw);
        const i32 slot = w->add_player("shooter", kTeamNone, false);
        REQUIRE(stest::select_item(*w, slot, "stormcaller_staff"));
        u32 dummy = 0;
        for (u32 i = 0; i < w->entities().high_water(); ++i) dummy = w->dummies().get(i) ? i : dummy;
        // Run until the dummy moves fast (phase ~0: crossing the centre).
        while (w->tick() % 256 != 250) stest::tick(*w, slot, stest::cmd(0.0f));
        const u32 lag = 8;
        const u32 past = w->tick() - lag;  // the frame the client rendered
        LagCompRecord rec;
        const EntityHandle dh = w->entities().handle_of(dummy);
        REQUIRE(sw->history.sample(dummy, dh.value, static_cast<f32>(past), &rec));
        CharacterHitboxSet then;
        sw->hitboxes->place(static_cast<HitboxPose>(rec.pose), rec.feet, rec.yaw, then);
        CharacterHitboxSet now;
        REQUIRE(ServerSpellTraceWorld::live_boxes(*w, *sw->hitboxes, dummy, now));
        CHECK(grim::length(now.boxes[0].center - then.boxes[0].center) > 8.0f);  // moved more than a head
        const Vec3 eye = spell_eye(w->player(static_cast<u32>(slot))->pm);
        const grim::Angles a = grim::vec_to_angles(then.boxes[0].center - eye);
        for (int t = 0; t < 30; ++t) stest::tick(*w, slot, stest::cmd(a.yaw, a.pitch));
        // Re-sample: the history moved on while idling; aim at the head lag ticks ago again.
        const u32 past2 = w->tick() - lag;
        REQUIRE(sw->history.sample(dummy, dh.value, static_cast<f32>(past2), &rec));
        sw->hitboxes->place(static_cast<HitboxPose>(rec.pose), rec.feet, rec.yaw, then);
        const grim::Angles a2 = grim::vec_to_angles(then.boxes[0].center - eye);
        sw->settings.unlag = unlag != 0;
        UserCmd c = stest::cmd(a2.yaw, a2.pitch, 0, 0, kButtonCast);
        c.interp_ticks = static_cast<u8>(lag);
        // tick() fills c.tick = w.tick(): target = now - 8.
        grim::Cvar* cv = grim::cvar_find("sv_unlag");
        REQUIRE(cv);
        cv->set_i(unlag);
        stest::tick(*w, slot, c);
        u8 group = 0;
        bool hit = false;
        for (const GameEvent& e : w->events()) {
            if (e.type == GameEventType::DamageTaken) {
                hit = true;
                group = static_cast<u8>(e.iparam & 0xFF);
            }
        }
        INFO("sv_unlag " << unlag);
        if (unlag) {
            CHECK(hit);
            CHECK(group == kHitHead);
            CHECK(sw->stats.rewinds == 1);
        } else {
            CHECK((!hit || group != kHitHead));
            CHECK(sw->stats.rewinds == 0);
        }
        cv->reset();
    }
}
