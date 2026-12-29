// Clip selection of the first-person item model (game/client/cl_viewmodel_anim.h): what a cast, a recharge, a channel
// and the inspect key start, what follows a clip that has ended, and the cross-fade.
#include "game/client/cl_viewmodel_anim.h"

#include "doctest.h"
#include "engine/core/math.h"

namespace {

using namespace game;
using doctest::Approx;
using Clip = ViewmodelClip;

// An item model with every clip: idle 4 s, draw 0.5 s, cast 0.4 s, cast_alt 0.8 s, recharge 2 s, inspect 3 s; at first
// it idles (the draw clip has played).
struct Item {
    ViewmodelClips clips;
    ViewmodelAnim anim;

    Item() {
        const f32 seconds[kViewmodelClipCount] = {4.0f, 0.5f, 0.4f, 0.8f, 2.0f, 3.0f};
        for (u32 i = 0; i < kViewmodelClipCount; ++i) {
            clips.index[i] = static_cast<i32>(i) + 10;
            clips.seconds[i] = seconds[i];
        }
        idle();
    }
    void idle() {
        anim = ViewmodelAnim{};
        play(Clip::Draw);
        advance(0.6f);
        advance(1.0f);  // past any fade
        REQUIRE(anim.clip == Clip::Idle);
    }
    bool play(Clip clip, f32 real_seconds = 0.0f) { return viewmodel_anim_play(anim, clips, clip, real_seconds); }
    // One frame; `frame` has the item's state (recharge, inspect key, channel).
    Clip advance(f32 dt, ViewmodelFrame frame = {}) {
        frame.dt = dt;
        viewmodel_anim_advance(anim, clips, frame);
        return anim.clip;
    }
    void remove(Clip clip) { clips.index[static_cast<u32>(clip)] = -1; }
};

ViewmodelFrame recharging(f32 seconds_left) {
    ViewmodelFrame f;
    f.recharge_seconds = seconds_left;
    return f;
}
ViewmodelFrame inspecting(f32 recharge_seconds = 0.0f) {
    ViewmodelFrame f = recharging(recharge_seconds);
    f.inspect = true;
    return f;
}

}  // namespace

TEST_CASE("viewmodel anim: clip names are the model's clip names") {
    CHECK(doctest::String(viewmodel_clip_name(Clip::Idle)) == "idle");
    CHECK(doctest::String(viewmodel_clip_name(Clip::CastAlt)) == "cast_alt");
    CHECK(doctest::String(viewmodel_clip_name(Clip::Recharge)) == "recharge");
    CHECK(doctest::String(viewmodel_clip_name(Clip::Inspect)) == "inspect");
}

TEST_CASE("viewmodel anim: a newly selected model plays draw without a fade, then loops idle") {
    Item item;
    item.anim = ViewmodelAnim{};
    REQUIRE(item.play(Clip::Draw));
    CHECK((item.anim.clip == Clip::Draw && item.anim.fades == 0 && !viewmodel_anim_loops(item.anim)));
    CHECK(viewmodel_anim_fade_weight(item.anim) == 0.0f);
    CHECK(viewmodel_anim_clip_index(item.anim, item.clips) == 11);
    CHECK(item.advance(0.25f) == Clip::Draw);
    CHECK(item.anim.time == Approx(0.25f));
    CHECK(item.advance(0.3f) == Clip::Idle);
    CHECK((item.anim.time == 0.0f && item.anim.fades == 0));  // it ends on idle's first frame: nothing to fade
    CHECK(viewmodel_anim_loops(item.anim));
    for (int i = 0; i < 100; ++i) CHECK(item.advance(0.37f) == Clip::Idle);
    CHECK((item.anim.time >= 0.0f && item.anim.time < 4.0f));
}

TEST_CASE("viewmodel anim: missing clips: an alt cast plays cast; without any clip the model idles") {
    Item item;
    REQUIRE(item.play(Clip::CastAlt));
    CHECK(item.anim.clip == Clip::CastAlt);
    item.remove(Clip::CastAlt);
    item.idle();
    REQUIRE(item.play(Clip::CastAlt));
    CHECK(item.anim.clip == Clip::Cast);
    item.remove(Clip::Cast);
    item.idle();
    CHECK_FALSE(item.play(Clip::CastAlt));
    CHECK(item.anim.clip == Clip::Idle);
    item.clips = ViewmodelClips{};
    CHECK_FALSE(item.play(Clip::Draw));
    CHECK(item.advance(0.1f, inspecting(5.0f)) == Clip::Idle);
    CHECK(viewmodel_anim_clip_index(item.anim, item.clips) == -1);
}

TEST_CASE("viewmodel anim: a cast restarts the clip and fades from the pose on screen") {
    Item item;
    const u32 fades = item.anim.fades;
    REQUIRE(item.play(Clip::Cast));
    CHECK(viewmodel_anim_fade_weight(item.anim) == Approx(1.0f));
    item.advance(kViewmodelFadeSeconds * 0.5f);
    CHECK(viewmodel_anim_fade_weight(item.anim) == Approx(0.5f));
    REQUIRE(item.play(Clip::Cast));  // the next cast of a fast item
    CHECK((item.anim.time == 0.0f && item.anim.fades == fades + 2));
    item.advance(kViewmodelFadeSeconds);
    CHECK(viewmodel_anim_fade_weight(item.anim) == 0.0f);
}

TEST_CASE("viewmodel anim: a recharge clip is stretched to the real recharge time") {
    Item item;
    for (const auto& [real_seconds, rate] : {std::pair(1.7f, 2.0f / 1.7f), std::pair(0.01f, 4.0f),
                                             std::pair(100.0f, 0.25f), std::pair(1.7f, 2.0f / 1.7f)}) {
        REQUIRE(item.play(Clip::Recharge, real_seconds));  // the clip is authored at 2 s; the stretch is limited
        CHECK(item.anim.rate == Approx(rate));
    }
    CHECK(item.advance(1.6f, recharging(0.1f)) == Clip::Recharge);
    CHECK(item.anim.time == Approx(1.6f * 2.0f / 1.7f));
    CHECK(item.advance(0.11f, recharging(0.02f)) == Clip::Idle);  // the little that is left starts no second clip
    CHECK(item.anim.rate == 1.0f);
}

TEST_CASE("viewmodel anim: a per-charge item repeats the recharge clip for each charge") {
    Item item;
    item.clips.seconds[static_cast<u32>(Clip::Recharge)] = 0.5f;
    REQUIRE(item.play(Clip::Recharge, 0.9f));  // 0.4 s delay + 0.5 s
    CHECK(item.advance(0.89f, recharging(0.01f)) == Clip::Recharge);
    CHECK(item.advance(0.02f, recharging(0.49f)) == Clip::Recharge);  // the next charge, at its own length
    CHECK((item.anim.time == 0.0f && item.anim.rate == Approx(0.5f / 0.49f)));
    CHECK(item.advance(0.5f) == Clip::Idle);
}

TEST_CASE("viewmodel anim: a recharge under way starts its clip from idle only, if enough is left") {
    Item item;
    CHECK(item.advance(0.016f, recharging(0.7f)) == Clip::Idle);  // under kViewmodelRechargeMinShare of the clip
    CHECK(item.advance(0.016f, recharging(1.5f)) == Clip::Recharge);
    CHECK(item.anim.rate == Approx(2.0f / 1.5f));
    item.idle();
    REQUIRE(item.play(Clip::Cast));
    CHECK(item.advance(0.1f, recharging(1.9f)) == Clip::Cast);  // not cut short
    CHECK(item.advance(0.31f, recharging(1.6f)) == Clip::Recharge);
}

TEST_CASE("viewmodel anim: inspect starts from idle only and a cast interrupts it") {
    Item item;
    CHECK(item.advance(0.016f, inspecting()) == Clip::Inspect);
    CHECK(item.advance(0.5f, inspecting()) == Clip::Inspect);
    CHECK(item.anim.time == Approx(0.5f));  // the key again does not restart it
    REQUIRE(item.play(Clip::Cast));
    CHECK(viewmodel_anim_fade_weight(item.anim) == Approx(1.0f));
    CHECK(item.advance(0.1f, inspecting()) == Clip::Cast);
    item.idle();
    CHECK(item.advance(0.016f, inspecting(1.8f)) == Clip::Recharge);  // a recharge wins over the key
}

TEST_CASE("viewmodel anim: a clip that ends before a due recharge holds its last frame, for a while") {
    ViewmodelFrame due;
    due.recharge_due = true;
    for (const bool recharge_comes : {true, false}) {
        Item item;
        REQUIRE(item.play(Clip::Cast));
        CHECK(item.advance(0.41f, due) == Clip::Cast);  // the 0.4 s cast is over; the item is empty
        CHECK(item.anim.time >= 0.4f);
        if (recharge_comes) {
            CHECK(item.advance(0.02f, recharging(2.0f)) == Clip::Recharge);
        } else {
            CHECK(item.advance(kViewmodelHoldSeconds * 0.5f, due) == Clip::Cast);
            item.advance(kViewmodelHoldSeconds * 0.5f, due);
            CHECK(item.advance(kViewmodelHoldSeconds * 0.5f, due) == Clip::Idle);
        }
    }
}

TEST_CASE("viewmodel anim: a channel swings round the cast pose while it lasts, then runs on to idle") {
    Item item;
    ViewmodelFrame channel;
    channel.channeling = true;
    const u32 idle_fades = item.anim.fades;
    for (const bool start_event : {true, false}) {  // a channel seen from idle starts the clip once
        if (start_event) REQUIRE(item.play(Clip::Cast));
        for (int i = 0; i < 300; ++i) item.advance(1.0f / 60.0f, channel);
        CHECK(item.anim.clip == Clip::Cast);
        f32 low = 1.0f, high = 0.0f;
        for (int i = 0; i < 60; ++i) {
            item.advance(1.0f / 60.0f, channel);
            low = grim::min(low, item.anim.time);
            high = grim::max(high, item.anim.time);
        }
        CHECK(low == Approx(0.4f * (kViewmodelChannelHoldShare - kViewmodelChannelSwing)).epsilon(0.01));
        CHECK(high == Approx(0.4f * (kViewmodelChannelHoldShare + kViewmodelChannelSwing)).epsilon(0.01));
        const u32 fades = item.anim.fades;
        CHECK(fades == idle_fades + (start_event ? 1 : 2));
        CHECK(item.advance(1.0f / 60.0f) == Clip::Cast);  // the clip runs on
        CHECK(item.anim.fades == fades);
        CHECK(item.advance(1.0f) == Clip::Idle);
    }
}
