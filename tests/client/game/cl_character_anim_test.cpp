// Animation of third-person characters (game/client/cl_character_anim.h): the direction
// quadrants and their hysteresis, walk / run / crouch, jump -> fall -> land, the playback rate
// from the speed, the upper-body clips (cast per focus class, recharge stretched to the real
// time, the channel loop, flinch), the full-body overrides (plant, seal, deaths by direction,
// victory and defeat), the cross-fade and layer weights, idle_alt, and the aim bend.
#include "doctest.h"

#include "game/client/cl_character_anim.h"
#include "game/client/cl_held.h"

namespace {

using namespace game;
using grim::Vec3;

// A model with every clip; lengths as the content tools make them.
CharacterClips full_clips() {
    CharacterClips c;
    const f32 seconds[kCharClipCount] = {2.0f, 4.0f, 1.0f, 1.0f, 0.8f,  0.8f, 0.8f, 0.8f, 2.0f, 1.2f,
                                         0.4f, 0.6f, 0.3f, 0.6f, 0.35f, 1.0f, 1.0f, 0.9f, 0.6f, 0.45f,
                                         2.0f, 0.3f, 2.0f, 2.0f, 1.2f,  1.2f, 1.2f, 1.2f, 2.5f, 2.5f};
    for (u32 i = 0; i < kCharClipCount; ++i) {
        c.index[i] = static_cast<i32>(i);
        c.seconds[i] = seconds[i];
    }
    return c;
}

CharacterInput standing(f32 dt = 1.0f / 60.0f) {
    CharacterInput in;
    in.dt = dt;
    in.seed = 3;
    return in;
}

// Runs `seconds` of frames with the same input (events only on the first frame).
void run(CharacterAnim& a, const CharacterClips& c, CharacterInput in, f32 seconds) {
    const u32 frames = static_cast<u32>(seconds / in.dt + 0.999f);
    for (u32 i = 0; i < frames; ++i) {
        character_anim_advance(a, c, in);
        in.cast = CharClip::Count;
        in.flinch = false;
        in.jumped = false;
    }
}

CharacterInput moving(Vec3 velocity, f32 yaw = 0.0f) {
    CharacterInput in = standing();
    in.velocity = velocity;
    in.yaw = yaw;
    return in;
}

}  // namespace

TEST_CASE("character anim: the clip names are the model contract") {
    CHECK(doctest::String(character_clip_name(CharClip::Idle)) == "idle");
    CHECK(doctest::String(character_clip_name(CharClip::StrafeLeft)) == "strafe_left");
    CHECK(doctest::String(character_clip_name(CharClip::CastStream)) == "cast_stream");
    CHECK(doctest::String(character_clip_name(CharClip::DeathRight)) == "death_right");
    CHECK(doctest::String(character_clip_name(CharClip::Defeat)) == "defeat");
    CHECK(character_clip_loops(CharClip::Run));
    CHECK(character_clip_loops(CharClip::Plant));
    CHECK_FALSE(character_clip_loops(CharClip::Cast));
    CHECK_FALSE(character_clip_loops(CharClip::Victory));
}

TEST_CASE("character anim: a model without the new clips falls back to the old seven") {
    CharacterClips c;  // the minions' blockout before the 30 clips: idle, walk, run, crouch_idle, cast, death, jump
    const CharClip old[] = {CharClip::Idle, CharClip::Walk,  CharClip::Run, CharClip::CrouchIdle,
                            CharClip::Cast, CharClip::Death, CharClip::Jump};
    for (const CharClip clip : old) {
        c.index[static_cast<u32>(clip)] = static_cast<i32>(clip) + 100;
        c.seconds[static_cast<u32>(clip)] = 1.0f;
    }
    character_clips_resolve(c);
    CHECK(c.index[static_cast<u32>(CharClip::StrafeLeft)] == static_cast<i32>(CharClip::Run) + 100);
    CHECK(c.index[static_cast<u32>(CharClip::RunBack)] == static_cast<i32>(CharClip::Walk) + 100);
    CHECK(c.index[static_cast<u32>(CharClip::Fall)] == static_cast<i32>(CharClip::Jump) + 100);
    CHECK(c.index[static_cast<u32>(CharClip::DeathLeft)] == static_cast<i32>(CharClip::Death) + 100);
    CHECK(c.index[static_cast<u32>(CharClip::CastWand)] == static_cast<i32>(CharClip::Cast) + 100);
    CHECK(c.index[static_cast<u32>(CharClip::Seal)] == static_cast<i32>(CharClip::CrouchIdle) + 100);
    CHECK_FALSE(c.has(CharClip::Recharge));  // no fallback: the upper layer shows nothing
    CHECK_FALSE(c.has(CharClip::Victory));
}

TEST_CASE("character anim: movement quadrants keep their direction near the 45-degree borders") {
    CHECK(move_dir_quadrant(0.0f, MoveDir::Forward) == MoveDir::Forward);
    CHECK(move_dir_quadrant(90.0f, MoveDir::Forward) == MoveDir::Left);
    CHECK(move_dir_quadrant(-90.0f, MoveDir::Forward) == MoveDir::Right);
    CHECK(move_dir_quadrant(180.0f, MoveDir::Forward) == MoveDir::Back);
    CHECK(move_dir_quadrant(-170.0f, MoveDir::Left) == MoveDir::Back);
    // Hysteresis: 50 degrees stays forward when going forward and left when going left.
    CHECK(move_dir_quadrant(50.0f, MoveDir::Forward) == MoveDir::Forward);
    CHECK(move_dir_quadrant(40.0f, MoveDir::Left) == MoveDir::Left);
    CHECK(move_dir_quadrant(45.0f + kMoveDirHysteresis + 1.0f, MoveDir::Forward) == MoveDir::Left);
    CHECK(move_dir_quadrant(45.0f - kMoveDirHysteresis - 1.0f, MoveDir::Left) == MoveDir::Forward);
}

TEST_CASE("character anim: idle, walk, run, the backward and sideways clips, crouch") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    run(a, c, standing(), 0.5f);
    CHECK(a.base.clip == CharClip::Idle);
    run(a, c, moving(Vec3(100.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.clip == CharClip::Walk);
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.clip == CharClip::Run);
    run(a, c, moving(Vec3(160.0f, 0.0f, 0.0f)), 0.3f);  // between the run thresholds: still running
    CHECK(a.base.clip == CharClip::Run);
    run(a, c, moving(Vec3(-250.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.clip == CharClip::RunBack);
    run(a, c, moving(Vec3(-90.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.clip == CharClip::WalkBack);
    // Facing +Y (yaw 90): moving +Y is forward, +X is to her right, -X to her left.
    run(a, c, moving(Vec3(230.0f, 0.0f, 0.0f), 90.0f), 0.3f);
    CHECK(a.base.clip == CharClip::StrafeRight);
    run(a, c, moving(Vec3(-230.0f, 0.0f, 0.0f), 90.0f), 0.3f);
    CHECK(a.base.clip == CharClip::StrafeLeft);
    CharacterInput crouch = moving(Vec3(80.0f, 0.0f, 0.0f));
    crouch.crouched = true;
    run(a, c, crouch, 0.3f);
    CHECK(a.base.clip == CharClip::CrouchWalk);
    crouch.velocity = Vec3();
    run(a, c, crouch, 0.3f);
    CHECK(a.base.clip == CharClip::CrouchIdle);
}

TEST_CASE("character anim: the playback rate follows the speed so the feet do not slide") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    run(a, c, moving(Vec3(240.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.rate == doctest::Approx(1.0f));
    run(a, c, moving(Vec3(300.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.rate == doctest::Approx(300.0f / 240.0f));
    run(a, c, moving(Vec3(50.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.clip == CharClip::Walk);
    CHECK(a.base.rate == doctest::Approx(0.5f));
    run(a, c, moving(Vec3(20.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.rate == doctest::Approx(kCharMinRate));
    run(a, c, moving(Vec3(1000.0f, 0.0f, 0.0f)), 0.3f);
    CHECK(a.base.rate == doctest::Approx(kCharMaxRate));
    CHECK(character_clip_design_speed(CharClip::CrouchWalk) == doctest::Approx(85.0f));
    CHECK(character_clip_design_speed(CharClip::StrafeLeft) == doctest::Approx(230.0f));
}

TEST_CASE("character anim: a jump plays jump, then fall, then land, then the locomotion") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    run(a, c, standing(), 0.5f);
    CharacterInput air = standing();
    air.on_ground = false;
    air.velocity = Vec3(0.0f, 0.0f, 270.0f);
    air.jumped = true;
    run(a, c, air, 0.2f);
    CHECK(a.base.clip == CharClip::Jump);
    air.velocity = Vec3(0.0f, 0.0f, -100.0f);
    run(a, c, air, 0.4f);  // jump is 0.4 s
    CHECK(a.base.clip == CharClip::Fall);
    run(a, c, standing(), 1.0f / 60.0f);
    CHECK(a.base.clip == CharClip::Land);
    run(a, c, standing(), 0.2f);
    CHECK(a.base.clip == CharClip::Land);
    run(a, c, standing(), 0.2f);  // land is 0.3 s
    CHECK(a.base.clip == CharClip::Idle);
}

TEST_CASE("character anim: walking off a ledge falls without a jump; a step down shows nothing") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.5f);
    CharacterInput air = moving(Vec3(250.0f, 0.0f, -20.0f));
    air.on_ground = false;
    run(a, c, air, 0.05f);  // a step down
    CHECK(a.base.clip == CharClip::Run);
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.1f);
    CHECK(a.base.clip == CharClip::Run);  // no landing after a hop that short
    run(a, c, air, 0.5f);
    CHECK(a.base.clip == CharClip::Fall);
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 1.0f / 60.0f);
    CHECK(a.base.clip == CharClip::Land);
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.15f);  // moving on: the landing is cut short
    CHECK(a.base.clip == CharClip::Run);
}

TEST_CASE("character anim: a cast plays its focus class's clip on the upper layer, which fades in and out") {
    const CharacterClips c = full_clips();
    CHECK(focus_cast_clip(FocusClass::Wand) == CharClip::CastWand);
    CHECK(focus_cast_clip(FocusClass::Staff) == CharClip::Cast);
    CHECK(focus_cast_clip(FocusClass::Bow) == CharClip::CastBow);
    CHECK(focus_cast_clip(FocusClass::Lance) == CharClip::Cast);
    CHECK(focus_cast_clip(FocusClass::Dagger) == CharClip::Melee);
    CHECK(focus_cast_clip(FocusClass::Tome) == CharClip::CastTome);
    CHECK(focus_cast_clip(FocusClass::Censer) == CharClip::CastStream);
    CHECK(focus_cast_clip(FocusClass::Thrown) == CharClip::CastThrow);
    CharacterAnim a;
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.5f);
    CHECK(a.upper_weight == 0.0f);
    CharacterInput in = moving(Vec3(250.0f, 0.0f, 0.0f));
    in.cast = CharClip::CastWand;
    run(a, c, in, 1.0f / 60.0f);
    CHECK(a.upper.clip == CharClip::CastWand);
    CHECK(a.upper_weight > 0.0f);
    CHECK(a.upper_weight < 0.5f);         // fades in, never pops
    CHECK(a.base.clip == CharClip::Run);  // the legs keep running
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.2f);
    CHECK(a.upper_weight == doctest::Approx(1.0f));
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.2f);  // the 0.35 s clip has ended
    CHECK(a.upper_weight < 1.0f);
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.2f);
    CHECK(a.upper_weight == 0.0f);
}

TEST_CASE("character anim: recharge plays at the rate that fits the real recharge time") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    CharacterInput in = standing();
    in.recharging = true;
    in.recharge_seconds = 1.0f;  // the clip is 2 s
    run(a, c, in, 0.1f);
    CHECK(a.upper.clip == CharClip::Recharge);
    CHECK(a.upper.rate == doctest::Approx(2.0f).epsilon(0.05));
    in.recharge_seconds = 4.0f;
    CharacterAnim b;
    run(b, c, in, 0.1f);
    CHECK(b.upper.rate == doctest::Approx(0.5f).epsilon(0.05));
    in.recharge_seconds = 100.0f;
    CharacterAnim d;
    run(d, c, in, 0.1f);
    CHECK(d.upper.rate == doctest::Approx(0.25f));  // clamped
    run(b, c, standing(), 0.3f);
    CHECK_FALSE(b.upper_active);
    CHECK(b.upper_weight == 0.0f);
}

TEST_CASE("character anim: a channel loops its pose while the bool is set; a flinch does not interrupt a cast") {
    const CharacterClips c = full_clips();
    CHECK(focus_channel_clip(FocusClass::Tome) == CharClip::CastTome);
    CHECK(focus_channel_clip(FocusClass::Staff) == CharClip::CastStream);
    CharacterAnim a;
    CharacterInput in = standing();
    in.channeling = true;
    in.channel_clip = CharClip::CastTome;
    run(a, c, in, 3.0f);  // longer than the 1 s clip: it loops
    CHECK(a.upper.clip == CharClip::CastTome);
    CHECK(a.upper_active);
    CHECK(a.upper_weight == doctest::Approx(1.0f));
    run(a, c, standing(), 0.3f);
    CHECK(a.upper_weight == 0.0f);

    CharacterInput cast = standing();
    cast.cast = CharClip::Cast;
    run(a, c, cast, 0.1f);
    CharacterInput hit = standing();
    hit.flinch = true;
    run(a, c, hit, 1.0f / 60.0f);
    CHECK(a.upper.clip == CharClip::Cast);
    run(a, c, standing(), 1.0f);
    run(a, c, hit, 1.0f / 60.0f);
    CHECK(a.upper.clip == CharClip::Flinch);
}

TEST_CASE("character anim: plant and seal override the whole body and switch the upper layer off") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    CharacterInput in = standing();
    in.recharging = true;
    run(a, c, in, 0.5f);
    CHECK(a.upper_weight > 0.0f);
    in.planting = true;
    run(a, c, in, 0.5f);
    CHECK(a.base.clip == CharClip::Plant);
    CHECK(a.upper_weight == 0.0f);
    CHECK(a.aim_weight == 0.0f);
    in.planting = false;
    in.sealing = true;
    run(a, c, in, 0.5f);
    CHECK(a.base.clip == CharClip::Seal);
}

TEST_CASE("character anim: the death follows the killing hit's direction and starts fast") {
    // Facing +X (yaw 0).
    CHECK(character_death_clip(Vec3(-1.0f, 0.0f, 0.0f), 0.0f) == CharClip::Death);  // hit from the front: backward
    CHECK(character_death_clip(Vec3(1.0f, 0.0f, 0.0f), 0.0f) == CharClip::DeathFront);
    CHECK(character_death_clip(Vec3(0.0f, 1.0f, 0.0f), 0.0f) == CharClip::DeathLeft);  // pushed to her left
    CHECK(character_death_clip(Vec3(0.0f, -1.0f, 0.0f), 0.0f) == CharClip::DeathRight);
    CHECK(character_death_clip(Vec3(0.0f, 0.0f, -1.0f), 0.0f) == CharClip::Death);  // no direction
    // Facing +Y: a hit travelling +Y is from behind.
    CHECK(character_death_clip(Vec3(0.0f, 1.0f, 0.0f), 90.0f) == CharClip::DeathFront);

    const CharacterClips c = full_clips();
    CharacterAnim a;
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 0.5f);
    CharacterInput dead = standing();
    dead.alive = false;
    dead.death_clip = CharClip::DeathLeft;
    run(a, c, dead, 1.0f / 60.0f);
    CHECK(a.base.clip == CharClip::DeathLeft);
    CHECK(a.base.fade_total == doctest::Approx(kCharDeathFadeSeconds));
    dead.death_clip = CharClip::DeathRight;  // a later hit does not change the fall
    run(a, c, dead, 2.0f);
    CHECK(a.base.clip == CharClip::DeathLeft);
    CHECK(a.base.time > 1.2f);  // held on the last frame (sampling clamps)
}

TEST_CASE("character anim: victory and defeat for the living when the round ends, held to the next round") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    CharacterInput in = standing();
    in.round = RoundOutcome::Won;
    run(a, c, in, 4.0f);
    CHECK(a.base.clip == CharClip::Victory);
    in.round = RoundOutcome::Lost;
    CharacterAnim b;
    run(b, c, in, 0.5f);
    CHECK(b.base.clip == CharClip::Defeat);
    in.alive = false;  // the dead stay dead
    CharacterAnim d;
    run(d, c, in, 0.5f);
    CHECK(d.base.clip == CharClip::Death);
    run(a, c, standing(), 0.5f);  // the next round
    CHECK(a.base.clip == CharClip::Idle);
}

TEST_CASE("character anim: every change cross-fades from the clip that played") {
    const CharacterClips c = full_clips();
    CharacterAnim a;
    run(a, c, standing(), 0.5f);
    CHECK(clip_track_weight(a.base) == 1.0f);
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), 1.0f / 60.0f);
    CHECK(a.base.clip == CharClip::Run);
    CHECK(a.base.from == CharClip::Idle);
    CHECK(a.base.fade_total == doctest::Approx(kCharFadeSeconds));
    const f32 w0 = clip_track_weight(a.base);
    CHECK(w0 == 0.0f);  // the frame of the change still shows the pose on screen
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), kCharFadeSeconds * 0.5f);
    const f32 w1 = clip_track_weight(a.base);
    CHECK(w1 > w0);
    CHECK(w1 < 1.0f);
    run(a, c, moving(Vec3(250.0f, 0.0f, 0.0f)), kCharFadeSeconds);
    CHECK(clip_track_weight(a.base) == 1.0f);
    // A change of mind mid-fade keeps fading from the clip that still dominates.
    run(a, c, standing(), 1.0f / 60.0f);
    run(a, c, moving(Vec3(-250.0f, 0.0f, 0.0f)), 1.0f / 60.0f);
    CHECK(a.base.clip == CharClip::RunBack);
    CHECK(a.base.from == CharClip::Run);
}

TEST_CASE("character anim: idle_alt now and then, never while turning or just after a cast") {
    const CharacterClips c = full_clips();
    const f32 delay = character_idle_alt_delay(3, 0);
    CHECK(delay >= 6.0f);
    CHECK(delay <= 14.0f);
    CHECK(character_idle_alt_delay(3, 0) == character_idle_alt_delay(3, 0));
    CHECK(character_idle_alt_delay(3, 0) != character_idle_alt_delay(4, 0));
    CharacterAnim a;
    run(a, c, standing(), delay + 0.1f);
    CHECK(a.base.clip == CharClip::IdleAlt);
    run(a, c, standing(), 4.1f);
    CHECK(a.base.clip == CharClip::Idle);
    CHECK(a.idle_alts == 1);

    CharacterAnim turning;
    CharacterInput in = standing();
    for (u32 i = 0; i < 20 * 60; ++i) {
        in.yaw += 90.0f * in.dt;  // turning at 90 degrees per second
        character_anim_advance(turning, c, in);
    }
    CHECK(turning.idle_alts == 0);
}

TEST_CASE("character anim: the aim pitch is clamped and spread over spine, chest and neck") {
    const AimBend level = character_aim_bend(0.0f);
    CHECK(level.spine == 0.0f);
    CHECK(level.neck == 0.0f);
    const AimBend down = character_aim_bend(40.0f);
    CHECK(down.spine + down.chest + down.neck == doctest::Approx(40.0f * kAimPitchShare));
    CHECK(down.spine > 0.0f);
    CHECK(down.chest > down.spine);
    const AimBend up = character_aim_bend(-89.0f);
    CHECK(up.spine + up.chest + up.neck == doctest::Approx(-kAimPitchLimit * kAimPitchShare));
    CHECK(up.neck < 0.0f);
}
