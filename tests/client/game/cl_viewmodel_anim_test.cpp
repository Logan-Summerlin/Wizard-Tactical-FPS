// Clip selection of the first-person item model (game/client/cl_viewmodel_anim.h): what a cast, a
// recharge and the inspect key start, what follows a clip that has ended, and the cross-fade.
#include "doctest.h"

#include "game/client/cl_viewmodel_anim.h"

namespace {

using namespace game;

// A model with every clip: idle 4 s, draw 0.5 s, cast 0.4 s, cast_alt 0.8 s, recharge 2 s, inspect 3 s.
ViewmodelClips full_clips() {
    ViewmodelClips c;
    const f32 seconds[kViewmodelClipCount] = {4.0f, 0.5f, 0.4f, 0.8f, 2.0f, 3.0f};
    for (u32 i = 0; i < kViewmodelClipCount; ++i) {
        c.index[i] = static_cast<i32>(i) + 10;
        c.seconds[i] = seconds[i];
    }
    return c;
}

ViewmodelFrame frame(f32 dt, f32 recharge_seconds = 0.0f, bool inspect = false) {
    ViewmodelFrame f;
    f.dt = dt;
    f.recharge_seconds = recharge_seconds;
    f.inspect = inspect;
    return f;
}

// An animation that sits in idle (the draw clip has played).
ViewmodelAnim idle_anim(const ViewmodelClips& clips) {
    ViewmodelAnim a;
    viewmodel_anim_play(a, clips, ViewmodelClip::Draw);
    viewmodel_anim_advance(a, clips, frame(0.6f));
    REQUIRE(a.clip == ViewmodelClip::Idle);
    viewmodel_anim_advance(a, clips, frame(1.0f));  // past any fade
    return a;
}

}  // namespace

TEST_CASE("viewmodel anim: clip names are the model's clip names") {
    CHECK(doctest::String(viewmodel_clip_name(ViewmodelClip::Idle)) == "idle");
    CHECK(doctest::String(viewmodel_clip_name(ViewmodelClip::CastAlt)) == "cast_alt");
    CHECK(doctest::String(viewmodel_clip_name(ViewmodelClip::Recharge)) == "recharge");
    CHECK(doctest::String(viewmodel_clip_name(ViewmodelClip::Inspect)) == "inspect");
}

TEST_CASE("viewmodel anim: a newly selected model plays draw without a fade, then idle") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a;
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Draw));
    CHECK(a.clip == ViewmodelClip::Draw);
    CHECK(a.fades == 0);
    CHECK(viewmodel_anim_fade_weight(a) == 0.0f);
    CHECK(viewmodel_anim_clip_index(a, clips) == 11);
    CHECK_FALSE(viewmodel_anim_loops(a));

    viewmodel_anim_advance(a, clips, frame(0.25f));
    CHECK(a.clip == ViewmodelClip::Draw);
    CHECK(a.time == doctest::Approx(0.25f));

    viewmodel_anim_advance(a, clips, frame(0.3f));
    CHECK(a.clip == ViewmodelClip::Idle);
    CHECK(a.time == 0.0f);
    CHECK(a.fades == 0);  // a clip ends on idle's first frame: nothing to fade
    CHECK(viewmodel_anim_loops(a));
}

TEST_CASE("viewmodel anim: a model without clips idles and refuses every other clip") {
    const ViewmodelClips none;
    ViewmodelAnim a;
    CHECK_FALSE(viewmodel_anim_play(a, none, ViewmodelClip::Draw));
    CHECK_FALSE(viewmodel_anim_play(a, none, ViewmodelClip::CastAlt));
    viewmodel_anim_advance(a, none, frame(0.1f, 5.0f, true));
    CHECK(a.clip == ViewmodelClip::Idle);
    CHECK(viewmodel_anim_clip_index(a, none) == -1);
}

TEST_CASE("viewmodel anim: an alt cast plays cast_alt, or cast on a model without it") {
    ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::CastAlt));
    CHECK(a.clip == ViewmodelClip::CastAlt);

    clips.index[static_cast<u32>(ViewmodelClip::CastAlt)] = -1;
    a = idle_anim(clips);
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::CastAlt));
    CHECK(a.clip == ViewmodelClip::Cast);

    clips.index[static_cast<u32>(ViewmodelClip::Cast)] = -1;
    a = idle_anim(clips);
    CHECK_FALSE(viewmodel_anim_play(a, clips, ViewmodelClip::CastAlt));
    CHECK(a.clip == ViewmodelClip::Idle);
}

TEST_CASE("viewmodel anim: a cast restarts the clip and fades from the pose on screen") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    const u32 fades = a.fades;
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Cast));
    CHECK(a.fades == fades + 1);
    CHECK(viewmodel_anim_fade_weight(a) == doctest::Approx(1.0f));

    viewmodel_anim_advance(a, clips, frame(kViewmodelFadeSeconds * 0.5f));
    CHECK(viewmodel_anim_fade_weight(a) == doctest::Approx(0.5f));
    CHECK(a.time == doctest::Approx(kViewmodelFadeSeconds * 0.5f));

    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Cast));  // the next cast of a fast item
    CHECK(a.time == 0.0f);
    CHECK(a.fades == fades + 2);

    viewmodel_anim_advance(a, clips, frame(kViewmodelFadeSeconds));
    CHECK(viewmodel_anim_fade_weight(a) == 0.0f);
}

TEST_CASE("viewmodel anim: a recharge clip is stretched to the real recharge time") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    // The clip is authored at 2 s; the Wizard's recharge takes 1.7 s.
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Recharge, 1.7f));
    CHECK(a.rate == doctest::Approx(2.0f / 1.7f));

    viewmodel_anim_advance(a, clips, frame(1.6f, 0.1f));
    CHECK(a.clip == ViewmodelClip::Recharge);
    CHECK(a.time == doctest::Approx(1.6f * 2.0f / 1.7f));

    // It ends with the recharge; the little that may be left of the recharge starts no second clip.
    viewmodel_anim_advance(a, clips, frame(0.11f, 0.02f));
    CHECK(a.clip == ViewmodelClip::Idle);
    CHECK(a.rate == 1.0f);
}

TEST_CASE("viewmodel anim: the stretch of a clip is limited") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Recharge, 0.01f));
    CHECK(a.rate == doctest::Approx(4.0f));
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Recharge, 100.0f));
    CHECK(a.rate == doctest::Approx(0.25f));
}

TEST_CASE("viewmodel anim: a per-charge item repeats the recharge clip for each charge") {
    ViewmodelClips clips = full_clips();
    clips.seconds[static_cast<u32>(ViewmodelClip::Recharge)] = 0.5f;
    ViewmodelAnim a = idle_anim(clips);
    // First charge: 0.4 s delay + 0.5 s.
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Recharge, 0.9f));
    viewmodel_anim_advance(a, clips, frame(0.89f, 0.01f));
    CHECK(a.clip == ViewmodelClip::Recharge);

    // The first charge is in and the next has begun: the clip plays again, at its own length.
    viewmodel_anim_advance(a, clips, frame(0.02f, 0.49f));
    CHECK(a.clip == ViewmodelClip::Recharge);
    CHECK(a.time == 0.0f);
    CHECK(a.rate == doctest::Approx(0.5f / 0.49f));

    // The last charge is in.
    viewmodel_anim_advance(a, clips, frame(0.5f, 0.0f));
    CHECK(a.clip == ViewmodelClip::Idle);
}

TEST_CASE("viewmodel anim: a recharge under way starts its clip from idle only") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    // Too little left (under kViewmodelRechargeMinShare of the 2 s clip): stays idle.
    viewmodel_anim_advance(a, clips, frame(0.016f, 0.7f));
    CHECK(a.clip == ViewmodelClip::Idle);
    // Enough left: the clip plays, stretched to what is left.
    viewmodel_anim_advance(a, clips, frame(0.016f, 1.5f));
    CHECK(a.clip == ViewmodelClip::Recharge);
    CHECK(a.rate == doctest::Approx(2.0f / 1.5f));

    // A cast clip is not cut short by a recharge that is already running.
    a = idle_anim(clips);
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Cast));
    viewmodel_anim_advance(a, clips, frame(0.1f, 1.9f));
    CHECK(a.clip == ViewmodelClip::Cast);
    viewmodel_anim_advance(a, clips, frame(0.31f, 1.6f));
    CHECK(a.clip == ViewmodelClip::Recharge);
}

TEST_CASE("viewmodel anim: inspect starts from idle only and a cast interrupts it") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    viewmodel_anim_advance(a, clips, frame(0.016f, 0.0f, true));
    CHECK(a.clip == ViewmodelClip::Inspect);

    // The key again while it plays does not restart it.
    viewmodel_anim_advance(a, clips, frame(0.5f, 0.0f, true));
    CHECK(a.clip == ViewmodelClip::Inspect);
    CHECK(a.time == doctest::Approx(0.5f));

    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Cast));
    CHECK(a.clip == ViewmodelClip::Cast);
    CHECK(viewmodel_anim_fade_weight(a) == doctest::Approx(1.0f));

    // Not during a cast.
    viewmodel_anim_advance(a, clips, frame(0.1f, 0.0f, true));
    CHECK(a.clip == ViewmodelClip::Cast);

    // A recharge under way wins over the key.
    a = idle_anim(clips);
    viewmodel_anim_advance(a, clips, frame(0.016f, 1.8f, true));
    CHECK(a.clip == ViewmodelClip::Recharge);
}

TEST_CASE("viewmodel anim: a clip that ends before a due recharge holds its last frame") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    ViewmodelFrame due = frame(0.41f);
    due.recharge_due = true;
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Cast));
    viewmodel_anim_advance(a, clips, due);  // the 0.4 s cast is over; the item is empty
    CHECK(a.clip == ViewmodelClip::Cast);
    CHECK(a.time >= 0.4f);

    // The recharge begins (its event, or the state alone): the recharge clip takes over.
    ViewmodelAnim b = a;
    due.dt = 0.02f;
    due.recharge_due = false;
    due.recharge_seconds = 2.0f;
    viewmodel_anim_advance(b, clips, due);
    CHECK(b.clip == ViewmodelClip::Recharge);

    // No recharge comes: idle after kViewmodelHoldSeconds.
    due.recharge_due = true;
    due.recharge_seconds = 0.0f;
    due.dt = kViewmodelHoldSeconds * 0.5f;
    viewmodel_anim_advance(a, clips, due);
    CHECK(a.clip == ViewmodelClip::Cast);
    viewmodel_anim_advance(a, clips, due);
    viewmodel_anim_advance(a, clips, due);
    CHECK(a.clip == ViewmodelClip::Idle);
}

TEST_CASE("viewmodel anim: the idle time stays inside the clip") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    for (int i = 0; i < 100; ++i) viewmodel_anim_advance(a, clips, frame(0.37f));
    CHECK(a.clip == ViewmodelClip::Idle);
    CHECK(a.time >= 0.0f);
    CHECK(a.time < 4.0f);
}

TEST_CASE("viewmodel anim: a channel holds the cast pose while it lasts, then runs on to idle") {
    const ViewmodelClips clips = full_clips();
    ViewmodelAnim a = idle_anim(clips);
    REQUIRE(viewmodel_anim_play(a, clips, ViewmodelClip::Cast));  // the ChannelStart
    ViewmodelFrame f = frame(1.0f / 60.0f);
    f.channeling = true;
    for (int i = 0; i < 300; ++i) viewmodel_anim_advance(a, clips, f);  // 5 s of channel
    CHECK(a.clip == ViewmodelClip::Cast);
    CHECK(a.time == doctest::Approx(0.4f * kViewmodelChannelHoldShare));
    const u32 fades = a.fades;
    f.channeling = false;
    viewmodel_anim_advance(a, clips, f);
    CHECK(a.clip == ViewmodelClip::Cast);  // no restart: the clip runs on
    CHECK(a.fades == fades);
    for (int i = 0; i < 60; ++i) viewmodel_anim_advance(a, clips, f);
    CHECK(a.clip == ViewmodelClip::Idle);
    // A channel seen from idle (its start event missed) starts the cast clip once.
    f.channeling = true;
    viewmodel_anim_advance(a, clips, f);
    CHECK(a.clip == ViewmodelClip::Cast);
    const u32 started = a.fades;
    for (int i = 0; i < 100; ++i) viewmodel_anim_advance(a, clips, f);
    CHECK(a.fades == started);
}
