// Animation of third-person characters (game/client/cl_character_anim.h): locomotion clips and their rate, the air and
// landing, the upper-body clips, the full-body overrides, cross-fades, idle_alt and the aim bend.
#include "game/client/cl_character_anim.h"

#include <cmath>

#include "doctest.h"
#include "engine/core/math.h"

#include "game/client/cl_held.h"

namespace {

using namespace game;
using doctest::Approx;
using grim::Vec3;

constexpr f32 kFrame = 1.0f / 60.0f;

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

CharacterInput moving(Vec3 velocity, f32 yaw = 0.0f) {
    CharacterInput in;
    in.dt = kFrame;
    in.seed = 3;
    in.velocity = velocity;
    in.yaw = yaw;
    return in;
}
CharacterInput standing() { return moving(Vec3()); }
CharacterInput running() { return moving(Vec3(250.0f, 0.0f, 0.0f)); }

// A character that has stood for half a second.
struct Character {
    CharacterClips clips = full_clips();
    CharacterAnim anim;

    Character() { run(standing(), 0.5f); }
    // Runs `seconds` of frames with the same input (events only on the first one).
    void run(CharacterInput in, f32 seconds = kFrame) {
        const u32 frames = static_cast<u32>(seconds / in.dt + 0.999f);
        for (u32 i = 0; i < frames; ++i) {
            character_anim_advance(anim, clips, in);
            in.cast = CharClip::Count;
            in.flinch = in.jumped = false;
        }
    }
    CharClip base() const { return anim.base.clip; }
    CharClip upper() const { return anim.upper.clip; }
};

}  // namespace

TEST_CASE("character anim: clip names are the model contract; a model without the new clips falls back") {
    const auto name = [](CharClip c) { return doctest::String(character_clip_name(c)); };
    CHECK((name(CharClip::Idle) == "idle" && name(CharClip::StrafeLeft) == "strafe_left"));
    CHECK((name(CharClip::CastStream) == "cast_stream" && name(CharClip::Defeat) == "defeat"));
    CHECK((character_clip_loops(CharClip::Run) && character_clip_loops(CharClip::Plant)));
    CHECK_FALSE((character_clip_loops(CharClip::Cast) || character_clip_loops(CharClip::Victory)));

    CharacterClips c;  // the minions' blockout has seven clips
    const auto index = [&c](CharClip clip) -> i32& { return c.index[static_cast<u32>(clip)]; };
    i32 next = 100;
    for (const CharClip clip : {CharClip::Idle, CharClip::Walk, CharClip::Run, CharClip::CrouchIdle, CharClip::Cast,
                                CharClip::Death, CharClip::Jump}) {
        index(clip) = next++;
        c.seconds[static_cast<u32>(clip)] = 1.0f;
    }
    character_clips_resolve(c);
    CHECK(index(CharClip::StrafeLeft) == index(CharClip::Run));
    CHECK(index(CharClip::RunBack) == index(CharClip::Walk));
    CHECK(index(CharClip::Fall) == index(CharClip::Jump));
    CHECK(index(CharClip::DeathLeft) == index(CharClip::Death));
    CHECK(index(CharClip::CastWand) == index(CharClip::Cast));
    CHECK(index(CharClip::Seal) == index(CharClip::CrouchIdle));
    CHECK_FALSE((c.has(CharClip::Recharge) || c.has(CharClip::Victory)));
}

TEST_CASE("character anim: movement quadrants keep their direction near the 45-degree borders") {
    struct Case {
        f32 angle;
        MoveDir before, after;
    };
    for (const Case& c :
         {Case{0.0f, MoveDir::Forward, MoveDir::Forward}, Case{90.0f, MoveDir::Forward, MoveDir::Left},
          Case{-90.0f, MoveDir::Forward, MoveDir::Right}, Case{180.0f, MoveDir::Forward, MoveDir::Back},
          Case{-170.0f, MoveDir::Left, MoveDir::Back}, Case{50.0f, MoveDir::Forward, MoveDir::Forward},
          Case{40.0f, MoveDir::Left, MoveDir::Left}, Case{46.0f + kMoveDirHysteresis, MoveDir::Forward, MoveDir::Left},
          Case{44.0f - kMoveDirHysteresis, MoveDir::Left, MoveDir::Forward}}) {
        CAPTURE(c.angle);
        CHECK(move_dir_quadrant(c.angle, c.before) == c.after);
    }
}

TEST_CASE("character anim: locomotion clips, played at the rate of the speed so the feet do not slide") {
    Character a;
    CHECK(a.base() == CharClip::Idle);
    struct Case {
        Vec3 velocity;
        f32 yaw;
        bool crouched;
        CharClip clip;
        f32 rate;
    };
    for (const Case& c :
         {Case{Vec3(90, 0, 0), 0, false, CharClip::Walk, 1.0f}, Case{Vec3(45, 0, 0), 0, false, CharClip::Walk, 0.5f},
          Case{Vec3(20, 0, 0), 0, false, CharClip::Walk, kCharMinRate},
          Case{Vec3(195, 0, 0), 0, false, CharClip::Run, 1.0f},
          Case{Vec3(250, 0, 0), 0, false, CharClip::Run, 250.0f / 195.0f},
          Case{Vec3(1000, 0, 0), 0, false, CharClip::Run, kCharMaxRate},
          Case{Vec3(160, 0, 0), 0, false, CharClip::Run, 160.0f / 195.0f},  // between the thresholds
          Case{Vec3(-250, 0, 0), 0, false, CharClip::RunBack, 0},
          Case{Vec3(-90, 0, 0), 0, false, CharClip::WalkBack, 0},
          Case{Vec3(190, 0, 0), 90, false, CharClip::StrafeRight, 1.0f},  // facing +Y
          Case{Vec3(-190, 0, 0), 90, false, CharClip::StrafeLeft, 1.0f},
          Case{Vec3(65, 0, 0), 0, true, CharClip::CrouchWalk, 1.0f},
          Case{Vec3(), 0, true, CharClip::CrouchIdle, 1.0f}}) {
        CAPTURE(character_clip_name(c.clip));
        CharacterInput in = moving(c.velocity, c.yaw);
        in.crouched = c.crouched;
        a.run(in, 0.3f);
        CHECK(a.base() == c.clip);
        if (c.rate > 0.0f) CHECK(a.anim.base.rate == Approx(c.rate));
    }
}

TEST_CASE("character anim: on a diagonal the hips turn to the way she goes") {
    const auto velocity = [](f32 degrees, f32 speed) {
        return Vec3(std::cos(grim::deg_to_rad(degrees)) * speed, std::sin(grim::deg_to_rad(degrees)) * speed, 0.0f);
    };
    struct Case {
        f32 way;
        bool crouched;
        CharClip clip;
        f32 leg_yaw;
    };
    for (const Case& c :
         {Case{40.0f, false, CharClip::Run, 40.0f}, Case{-30.0f, false, CharClip::Run, -30.0f},
          Case{75.0f, false, CharClip::StrafeLeft, -15.0f}, Case{160.0f, false, CharClip::RunBack, -20.0f},
          Case{40.0f, true, CharClip::CrouchWalk, 40.0f}, Case{90.0f, true, CharClip::CrouchWalk, 60.0f},
          Case{170.0f, true, CharClip::CrouchWalk, -10.0f}}) {
        CAPTURE(c.way);
        Character a;
        CharacterInput in = moving(velocity(c.way, 250.0f));
        in.crouched = c.crouched;
        a.run(in, 0.4f);
        CHECK(a.base() == c.clip);
        CHECK(a.anim.leg_yaw == Approx(c.leg_yaw).epsilon(0.001));
        a.run(standing(), 0.4f);
        CHECK(a.anim.leg_yaw == 0.0f);
    }
}

TEST_CASE("character anim: from one gait to the next the feet stay in step") {
    Character a;
    a.run(running(), 0.31f);
    const f32 run_share = std::fmod(a.anim.base.time / a.clips.length(CharClip::Run), 1.0f);
    a.run(moving(Vec3(0.0f, 250.0f, 0.0f)));
    REQUIRE(a.base() == CharClip::StrafeLeft);
    CHECK(a.anim.base.time / a.clips.length(CharClip::StrafeLeft) == Approx(run_share).epsilon(0.1));
    const f32 side_share = a.anim.base.time / a.clips.length(CharClip::StrafeLeft);
    a.run(moving(Vec3(-250.0f, 0.0f, 0.0f)));  // backward the cycle runs in reverse
    REQUIRE(a.base() == CharClip::RunBack);
    CHECK(a.anim.base.time / a.clips.length(CharClip::RunBack) == Approx(1.0f - side_share).epsilon(0.1));
}

TEST_CASE("character anim: jump, fall and land; a step down shows nothing") {
    Character a;
    CharacterInput air = moving(Vec3(0.0f, 0.0f, 270.0f));
    air.on_ground = false;
    air.jumped = true;
    a.run(air, 0.2f);
    CHECK(a.base() == CharClip::Jump);
    air.velocity.z = -100.0f;
    a.run(air, 0.4f);  // jump is 0.4 s
    CHECK(a.base() == CharClip::Fall);
    a.run(standing());
    CHECK(a.base() == CharClip::Land);
    a.run(standing(), 0.2f);
    CHECK(a.base() == CharClip::Land);
    a.run(standing(), 0.2f);  // land is 0.3 s
    CHECK(a.base() == CharClip::Idle);

    a.run(running(), 0.5f);
    CharacterInput ledge = moving(Vec3(250.0f, 0.0f, -20.0f));
    ledge.on_ground = false;
    a.run(ledge, 0.05f);
    CHECK(a.base() == CharClip::Run);
    a.run(running(), 0.1f);
    CHECK(a.base() == CharClip::Run);  // no landing after a hop that short
    a.run(ledge, 0.5f);
    CHECK(a.base() == CharClip::Fall);
    a.run(running());
    CHECK(a.base() == CharClip::Land);
    a.run(running(), 0.15f);  // moving on cuts the landing short
    CHECK(a.base() == CharClip::Run);
}

TEST_CASE("character anim: casts, channels and flinches on the upper layer") {
    const CharClip cast_clips[] = {CharClip::CastWand, CharClip::Cast,     CharClip::CastBow,    CharClip::Cast,
                                   CharClip::Melee,    CharClip::CastTome, CharClip::CastStream, CharClip::CastThrow};
    const FocusClass classes[] = {FocusClass::Wand,   FocusClass::Staff, FocusClass::Bow,    FocusClass::Lance,
                                  FocusClass::Dagger, FocusClass::Tome,  FocusClass::Censer, FocusClass::Thrown};
    for (usize i = 0; i < std::size(classes); ++i) CHECK(focus_cast_clip(classes[i]) == cast_clips[i]);
    CHECK(focus_channel_clip(FocusClass::Tome) == CharClip::CastTome);
    CHECK(focus_channel_clip(FocusClass::Staff) == CharClip::CastStream);

    Character a;
    a.run(running(), 0.5f);
    CHECK(a.anim.upper_weight == 0.0f);
    CharacterInput in = running();
    in.cast = CharClip::CastWand;
    a.run(in);
    CHECK((a.upper() == CharClip::CastWand && a.base() == CharClip::Run));  // the legs keep running
    CHECK((a.anim.upper_weight > 0.0f && a.anim.upper_weight < 0.5f));      // fades in, never pops
    a.run(running(), 0.2f);
    CHECK(a.anim.upper_weight == Approx(1.0f));
    a.run(running(), 0.2f);  // the 0.35 s clip has ended
    CHECK(a.anim.upper_weight < 1.0f);
    a.run(running(), 0.2f);
    CHECK(a.anim.upper_weight == 0.0f);

    in = standing();
    in.channeling = true;
    in.channel_clip = CharClip::CastTome;
    a.run(in, 3.0f);  // longer than the 1 s clip: it loops
    CHECK((a.upper() == CharClip::CastTome && a.anim.upper_weight == Approx(1.0f)));
    a.run(standing(), 0.3f);
    CHECK(a.anim.upper_weight == 0.0f);

    CharacterInput hit = standing();
    hit.flinch = true;
    in = standing();
    in.cast = CharClip::Cast;
    a.run(in, 0.1f);
    a.run(hit);
    CHECK(a.upper() == CharClip::Cast);  // a flinch does not interrupt a cast
    a.run(standing(), 1.0f);
    a.run(hit);
    CHECK(a.upper() == CharClip::Flinch);
}

TEST_CASE("character anim: recharge plays at the rate that fits the real recharge time") {
    for (const auto& [seconds, rate] : {std::pair(1.0f, 2.0f), std::pair(4.0f, 0.5f), std::pair(100.0f, 0.25f)}) {
        Character a;  // the clip is 2 s; the rate is clamped
        CharacterInput in = standing();
        in.recharging = true;
        in.recharge_seconds = seconds;
        a.run(in, 0.1f);
        CHECK(a.upper() == CharClip::Recharge);
        CHECK(a.anim.upper.rate == Approx(rate).epsilon(0.05));
        a.run(standing(), 0.3f);
        CHECK((!a.anim.upper_active && a.anim.upper_weight == 0.0f));
    }
}

TEST_CASE("character anim: plant, seal, the round's end and death override the whole body") {
    Character a;
    CharacterInput in = standing();
    in.recharging = true;
    a.run(in, 0.5f);
    CHECK(a.anim.upper_weight > 0.0f);
    in.planting = true;
    a.run(in, 0.5f);
    CHECK((a.base() == CharClip::Plant && a.anim.upper_weight == 0.0f && a.anim.aim_weight == 0.0f));
    in.planting = false;
    in.sealing = true;
    a.run(in, 0.5f);
    CHECK(a.base() == CharClip::Seal);

    in = standing();
    in.round = RoundOutcome::Won;
    a.run(in, 4.0f);  // held to the next round
    CHECK(a.base() == CharClip::Victory);
    a.run(standing(), 0.5f);
    CHECK(a.base() == CharClip::Idle);
    in.round = RoundOutcome::Lost;
    a.run(in, 0.5f);
    CHECK(a.base() == CharClip::Defeat);
    in.alive = false;  // the dead stay dead
    in.death_clip = CharClip::DeathLeft;
    a.run(in);
    CHECK((a.base() == CharClip::DeathLeft && a.anim.base.fade_total == Approx(kCharDeathFadeSeconds)));
    in.death_clip = CharClip::DeathRight;  // a later hit does not change the fall
    a.run(in, 2.0f);
    CHECK(a.base() == CharClip::DeathLeft);
    CHECK(a.anim.base.time > 1.2f);  // held on the last frame (sampling clamps)

    // A corpse that comes into view lies there; it does not fall again.
    CharacterAnim corpse;
    character_anim_advance(corpse, a.clips, in);
    CHECK(corpse.base.clip == CharClip::DeathRight);
    CHECK(corpse.base.time >= a.clips.length(CharClip::DeathRight));

    // The fall follows the killing hit's direction.
    CHECK(character_death_clip(Vec3(-1.0f, 0.0f, 0.0f), 0.0f) == CharClip::Death);  // from the front: backward
    CHECK(character_death_clip(Vec3(1.0f, 0.0f, 0.0f), 0.0f) == CharClip::DeathFront);
    CHECK(character_death_clip(Vec3(0.0f, 1.0f, 0.0f), 0.0f) == CharClip::DeathLeft);
    CHECK(character_death_clip(Vec3(0.0f, -1.0f, 0.0f), 0.0f) == CharClip::DeathRight);
    CHECK(character_death_clip(Vec3(0.0f, 0.0f, -1.0f), 0.0f) == CharClip::Death);  // no direction
    CHECK(character_death_clip(Vec3(0.0f, 1.0f, 0.0f), 90.0f) == CharClip::DeathFront);
}

TEST_CASE("character anim: every change cross-fades from the clip that played") {
    Character a;
    const ClipTrack& base = a.anim.base;
    CHECK(clip_track_weight(base) == 1.0f);
    a.run(running());
    CHECK((base.clip == CharClip::Run && base.from == CharClip::Idle && base.fade_total == Approx(kCharFadeSeconds)));
    CHECK(clip_track_weight(base) == 0.0f);  // the frame of the change still shows the pose on screen
    a.run(running(), kCharFadeSeconds * 0.5f);
    CHECK((clip_track_weight(base) > 0.0f && clip_track_weight(base) < 1.0f));
    a.run(running(), kCharFadeSeconds);
    CHECK(clip_track_weight(base) == 1.0f);
    a.run(standing());  // a change of mind mid-fade keeps fading from the clip that still dominates
    a.run(moving(Vec3(-250.0f, 0.0f, 0.0f)));
    CHECK((base.clip == CharClip::RunBack && base.from == CharClip::Run));
}

TEST_CASE("character anim: idle_alt now and then, never while turning") {
    const f32 delay = character_idle_alt_delay(3, 0);
    CHECK((delay >= 6.0f && delay <= 14.0f && delay != character_idle_alt_delay(4, 0)));
    Character a;
    a.run(standing(), delay - 0.4f);
    CHECK(a.base() == CharClip::IdleAlt);
    a.run(standing(), 4.1f);
    CHECK((a.base() == CharClip::Idle && a.anim.idle_alts == 1));
    Character turning;
    CharacterInput in = standing();
    for (u32 i = 0; i < 20 * 60; ++i) {
        in.yaw += 90.0f * in.dt;
        turning.run(in);
    }
    CHECK(turning.anim.idle_alts == 0);
}

TEST_CASE("character anim: the aim pitch is clamped and spread over spine, chest and neck") {
    for (const auto& [pitch, shown] :
         {std::pair(0.0f, 0.0f), std::pair(40.0f, 40.0f), std::pair(-89.0f, -kAimPitchLimit)}) {
        const AimBend bend = character_aim_bend(pitch);
        CHECK(bend.spine + bend.chest + bend.neck == Approx(shown * kAimPitchShare));
        CHECK((bend.spine * pitch >= 0.0f && bend.neck * pitch >= 0.0f));
        CHECK(std::abs(bend.chest) >= std::abs(bend.spine));
    }
}
