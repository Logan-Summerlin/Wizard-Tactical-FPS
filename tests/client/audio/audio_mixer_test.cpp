// engine/audio mixer: 2D playback, looping, pitch, distance attenuation,
// panning, the rear low-pass, occlusion, voice stealing, click-free stops and
// steals, entity channels, bus volumes and the output limiter. Everything runs
// on the offline null device, so results are deterministic.
#include <doctest.h>

#include "audio_test_util.h"
#include "engine/core/math_angles.h"

using namespace audio_test;

namespace {

// Loop-friendly signals at 48 kHz: 200 Hz (240-frame period) and 1 kHz (48).
std::vector<grim::i16> loop_sine(double freq, double amp, grim::u32 frames = 4800) {
    return sine(frames, freq, kRate, amp);
}

struct MixFixture : AudioFixture {
    grim::SoundId tone;     // 200 Hz, amplitude 0.5, loops seamlessly
    grim::SoundId hi_tone;  // 1 kHz, amplitude 0.9
    grim::SoundId white;    // noise, amplitude 0.5, loops
    grim::SoundId short_tone;  // 1 kHz, 4800 frames (one-shot use)
    grim::SoundId dc;       // constant 0.5

    explicit MixFixture(grim::u32 voices = 16, const char* tag = "mix") : AudioFixture(tag) {
        add_wav("sounds/tone.wav", loop_sine(200.0, 0.5));
        add_wav("sounds/hi.wav", loop_sine(1000.0, 0.9));
        add_wav("sounds/noise.wav", noise(48000, 0.5));
        add_wav("sounds/short.wav", loop_sine(1000.0, 0.5, 4800));
        add_wav("sounds/dc.wav", std::vector<grim::i16>(4800, 16384));
        start(voices);
        tone = load("sounds/tone.wav");
        hi_tone = load("sounds/hi.wav");
        white = load("sounds/noise.wav");
        short_tone = load("sounds/short.wav");
        dc = load("sounds/dc.wav");
    }
};

grim::PlayParams positional(grim::Vec3 pos, float radius = 1000.0f, grim::SoundClass cls = grim::SoundClass::World) {
    grim::PlayParams p = grim::PlayParams::at(pos);
    p.radius = radius;
    p.loop = true;
    p.sound_class = cls;
    return p;
}

grim::PlayParams looping_2d(grim::SoundClass cls = grim::SoundClass::World, int priority = -1) {
    grim::PlayParams p;
    p.loop = true;
    p.sound_class = cls;
    p.priority = priority;
    return p;
}

float g_occlusion = 0.0f;
grim::Vec3 g_last_source;
int g_occlusion_calls = 0;
float occlusion_fn(grim::Vec3 listener, grim::Vec3 source, void* user) {
    GRIM_UNUSED(listener);
    GRIM_UNUSED(user);
    g_last_source = source;
    ++g_occlusion_calls;
    return g_occlusion;
}

}  // namespace

TEST_CASE("mixer: 2D playback renders the source samples at the expected gain") {
    MixFixture fx;
    const std::vector<grim::i16> pcm = loop_sine(1000.0, 0.9);
    grim::PlayParams p;
    p.volume = 0.5f;
    const grim::VoiceHandle h = grim::sound_play(fx.hi_tone, p);
    REQUIRE(h.valid());
    CHECK(grim::sound_is_playing(h));
    const Stereo out = fx.mix(4800 + 1000);

    // The first block is the 1.3 ms start ramp: bounded by the target.
    const float gain = 0.5f * grim::kCenterGain;
    for (grim::u32 i = 0; i < 64; ++i) CHECK(std::fabs(out.l(i)) <= std::fabs(pcm[i] / 32768.0f * gain) + 1e-6f);
    // Then exact samples on both channels.
    double sum = 0.0, expected_sum = 0.0;
    for (grim::u32 i = 64; i < 4800; ++i) {
        const float expected = (static_cast<float>(pcm[i]) * (1.0f / 32768.0f)) * gain;
        REQUIRE(out.l(i) == doctest::Approx(expected).epsilon(1e-6));
        REQUIRE(out.r(i) == out.l(i));
        sum += out.l(i) * out.l(i);
        expected_sum += expected * expected;
    }
    CHECK(sum == doctest::Approx(expected_sum).epsilon(1e-5));
    // A one-shot ends: silence afterwards and the handle reports finished.
    for (grim::u32 i = 4800; i < 5800; ++i) REQUIRE(out.l(i) == 0.0f);
    CHECK_FALSE(grim::sound_is_playing(h));
    CHECK(grim::sound_effective_gain(h) == 0.0f);
    CHECK(grim::audio_stats().voices_active == 0);
}

TEST_CASE("mixer: looping sounds repeat seamlessly; one-shots stop") {
    MixFixture fx;
    // 1 kHz with a 4800-frame loop (100 periods): period-48 continuity across seams.
    const grim::VoiceHandle h = grim::sound_play(fx.hi_tone, looping_2d());
    REQUIRE(h.valid());
    const Stereo out = fx.mix(4800 * 5);
    for (grim::u32 i = 128; i + 4800 < out.frames(); ++i) REQUIRE(out.l(i) == out.l(i + 4800));
    for (grim::u32 i = 128; i + 48 < out.frames(); ++i) REQUIRE(out.l(i) == doctest::Approx(out.l(i + 48)).epsilon(1e-5));
    CHECK(grim::sound_is_playing(h));
    CHECK(max_jump(out, 64) < 0.13 * 0.9 * grim::kCenterGain + 0.005);

    // A short loop (100 frames, not a whole period) wraps exactly at its length.
    std::vector<grim::i16> ramp(100);
    for (int i = 0; i < 100; ++i) ramp[static_cast<size_t>(i)] = static_cast<grim::i16>(i * 300 - 15000);
    const std::vector<grim::u8> ramp_wav = make_wav(ramp, 1, kRate);
    grim::Result<grim::SoundId> loaded = grim::sound_load_memory("ramp", ramp_wav.data(), ramp_wav.size());
    REQUIRE(loaded.ok());
    const grim::SoundId ramp_id = loaded.value();
    grim::sound_stop_all();
    fx.mix(2048);
    grim::sound_play(ramp_id, looping_2d());
    const Stereo r = fx.mix(1000);
    for (grim::u32 i = 100; i < 1000; ++i) {
        const float expected = (static_cast<float>(ramp[i % 100]) * (1.0f / 32768.0f)) * grim::kCenterGain;
        REQUIRE(r.l(i) == doctest::Approx(expected).epsilon(1e-6));
    }
}

TEST_CASE("mixer: pitch resamples with linear interpolation") {
    MixFixture fx;
    grim::PlayParams p;
    p.pitch = 2.0f;
    const grim::VoiceHandle h = grim::sound_play(fx.short_tone, p);  // 4800 frames of 1 kHz
    REQUIRE(h.valid());
    Stereo out = fx.mix(2000);
    CHECK(grim::sound_is_playing(h));
    CHECK(zero_crossings(out, 0, 100, 2000) == doctest::Approx(2000.0 * 1900.0 / 48000.0).epsilon(0.03));
    out = fx.mix(1000);
    CHECK_FALSE(grim::sound_is_playing(h));  // 4800 source frames at 2x = 2400 output frames

    // Half speed: twice as long, half the frequency; interpolation keeps the level.
    p.pitch = 0.5f;
    const grim::VoiceHandle slow = grim::sound_play(fx.short_tone, p);
    out = fx.mix(9000);
    CHECK(grim::sound_is_playing(slow));
    CHECK(zero_crossings(out, 0, 200, 9000) == doctest::Approx(500.0 * 8800.0 / 48000.0).epsilon(0.03));
    CHECK(rms(out, 0, 200, 9000) == doctest::Approx(0.5 / std::sqrt(2.0) * grim::kCenterGain).epsilon(0.02));
    fx.mix(1000);
    CHECK_FALSE(grim::sound_is_playing(slow));

    // Pitch changes while playing.
    const grim::VoiceHandle live = grim::sound_play(fx.hi_tone, looping_2d());
    fx.mix(1000);
    grim::sound_set_pitch(live, 1.5f);
    out = fx.mix(4800);
    CHECK(zero_crossings(out, 0, 200, 4800) == doctest::Approx(1500.0 * 4600.0 / 48000.0).epsilon(0.03));
}

TEST_CASE("mixer: distance attenuation is monotonic and zero beyond the radius") {
    // The curve itself, for every class.
    for (int c = 0; c < static_cast<int>(grim::SoundClass::Count); ++c) {
        const grim::SoundClass cls = static_cast<grim::SoundClass>(c);
        float prev = 2.0f;
        for (int step = 0; step <= 220; ++step) {
            const float d = 5.0f * static_cast<float>(step);  // 0 .. 1100 in 5-unit steps
            const float g = grim::sound_distance_gain(d, 1100.0f, cls);
            CHECK(g <= prev);
            CHECK(g >= 0.0f);
            CHECK(g <= 1.0f);
            prev = g;
        }
        CHECK(grim::sound_distance_gain(0.0f, 1100.0f, cls) == 1.0f);
        CHECK(grim::sound_distance_gain(1100.0f, 1100.0f, cls) == 0.0f);
        CHECK(grim::sound_distance_gain(5000.0f, 1100.0f, cls) == 0.0f);
        CHECK(grim::sound_distance_gain(1099.0f, 1100.0f, cls) < 1e-4f);  // smooth approach to zero
        CHECK(grim::sound_distance_gain(500.0f, 0.0f, cls) == 1.0f);       // radius 0 = 2D
    }

    // Rendered: a front source at increasing distances.
    MixFixture fx;
    const float distances[] = {0.0f, 32.0f, 100.0f, 250.0f, 400.0f, 600.0f, 800.0f, 950.0f, 990.0f};
    double prev = 1e9;
    const double reference = rendered_rms(fx, fx.tone, positional({0.0f, 0.0f, 0.0f}), 0);
    CHECK(reference == doctest::Approx(0.5 / std::sqrt(2.0) * grim::kCenterGain).epsilon(0.02));
    for (float d : distances) {
        const double v = rendered_rms(fx, fx.tone, positional({d, 0.0f, 0.0f}), 0);
        CHECK(v <= prev + 1e-9);
        const double expected = reference * grim::sound_distance_gain(d, 1000.0f, grim::SoundClass::World);
        CHECK(v == doctest::Approx(expected).epsilon(0.02).scale(1e-3));
        prev = v;
    }
    // At and beyond the radius: exactly silent (virtual voice, still "playing").
    for (float d : {1000.0f, 1500.0f, 10000.0f}) {
        const grim::VoiceHandle h = grim::sound_play(fx.tone, positional({d, 0.0f, 0.0f}));
        const Stereo out = fx.mix(4800);
        CHECK(max_abs(out) == 0.0);
        CHECK(grim::sound_is_playing(h));
        CHECK(grim::sound_effective_gain(h) == 0.0f);
        grim::sound_stop(h);
        fx.mix(1024);
    }
    // Per-class shapes: spells carry further than footsteps at the same radius.
    CHECK(grim::sound_distance_gain(600.0f, 1100.0f, grim::SoundClass::Spell) >
          grim::sound_distance_gain(600.0f, 1100.0f, grim::SoundClass::Footstep));
}

TEST_CASE("mixer: equal-power panning follows the listener frame") {
    MixFixture fx;
    // Listener at the origin, facing +X: right = -Y.
    const double right_l = rendered_rms(fx, fx.tone, positional({0.0f, -200.0f, 0.0f}), 0);
    const double right_r = rendered_rms(fx, fx.tone, positional({0.0f, -200.0f, 0.0f}), 1);
    CHECK(right_r > 10.0 * right_l);
    const double left_l = rendered_rms(fx, fx.tone, positional({0.0f, 200.0f, 0.0f}), 0);
    const double left_r = rendered_rms(fx, fx.tone, positional({0.0f, 200.0f, 0.0f}), 1);
    CHECK(left_l > 10.0 * left_r);
    // Front: centred; equal power: L^2 + R^2 is constant around the listener.
    const double front_l = rendered_rms(fx, fx.tone, positional({200.0f, 0.0f, 0.0f}), 0);
    const double front_r = rendered_rms(fx, fx.tone, positional({200.0f, 0.0f, 0.0f}), 1);
    CHECK(front_l == doctest::Approx(front_r).epsilon(1e-4));
    const double diag_l = rendered_rms(fx, fx.tone, positional({141.42f, -141.42f, 0.0f}), 0);
    const double diag_r = rendered_rms(fx, fx.tone, positional({141.42f, -141.42f, 0.0f}), 1);
    CHECK(diag_r > diag_l);
    CHECK(diag_l * diag_l + diag_r * diag_r == doctest::Approx(front_l * front_l + front_r * front_r).epsilon(0.01));
    CHECK(right_l * right_l + right_r * right_r == doctest::Approx(front_l * front_l + front_r * front_r).epsilon(0.01));

    // Turn the listener to face +Y (yaw 90): +X is now on the right.
    fx.listener = grim::audio_listener_from_angles({0.0f, 0.0f, 0.0f}, grim::Angles(0.0f, 90.0f, 0.0f));
    fx.update();
    const double turned_l = rendered_rms(fx, fx.tone, positional({200.0f, 0.0f, 0.0f}), 0);
    const double turned_r = rendered_rms(fx, fx.tone, positional({200.0f, 0.0f, 0.0f}), 1);
    CHECK(turned_r > 10.0 * turned_l);

    // Moving a playing source across the head swaps the channels smoothly.
    fx.listener = grim::AudioListener();
    fx.update();
    const grim::VoiceHandle h = grim::sound_play(fx.tone, positional({0.0f, -200.0f, 0.0f}));
    fx.mix(2048);
    grim::sound_set_position(h, {0.0f, 200.0f, 0.0f});
    const Stereo out = fx.mix(4800);
    CHECK(rms(out, 0, 512) > 10.0 * rms(out, 1, 512));
    CHECK(max_jump(out) < 0.02);  // 200 Hz at amplitude <= 0.5: no click on the swap
}

TEST_CASE("mixer: sources behind the listener lose high frequencies") {
    MixFixture fx;
    auto measure = [&](grim::Vec3 pos, double* hf, double* level) {
        const grim::VoiceHandle h = grim::sound_play(fx.white, positional(pos));
        REQUIRE(h.valid());
        fx.mix(4096);
        const Stereo out = fx.mix(24000);
        *hf = hf_energy(out, 0);
        *level = rms(out, 0);
        grim::sound_stop(h);
        fx.mix(2048);
    };
    double hf_front = 0, hf_back = 0, lv_front = 0, lv_back = 0, hf_side = 0, lv_side = 0;
    measure({200.0f, 0.0f, 0.0f}, &hf_front, &lv_front);
    measure({-200.0f, 0.0f, 0.0f}, &hf_back, &lv_back);
    measure({0.0f, 200.0f, 0.0f}, &hf_side, &lv_side);
    CHECK(hf_back < 0.5 * hf_front);  // the 4 kHz one-pole removes most first-difference energy of white noise
    CHECK(lv_back < lv_front);
    CHECK(lv_back > 0.3 * lv_front);  // a tone-colour cue, not a volume cut
    // Side sources are not filtered (behind = 0): their high-frequency content
    // per unit of level matches the front source.
    CHECK(hf_side / (lv_side * lv_side) == doctest::Approx(hf_front / (lv_front * lv_front)).epsilon(0.05));

    // The low frequencies pass: a 200 Hz tone behind is barely quieter.
    const double tone_front = rendered_rms(fx, fx.tone, positional({200.0f, 0.0f, 0.0f}), 0);
    const double tone_back = rendered_rms(fx, fx.tone, positional({-200.0f, 0.0f, 0.0f}), 0);
    CHECK(tone_back == doctest::Approx(tone_front).epsilon(0.02));
}

TEST_CASE("mixer: occlusion attenuates by 6 dB with a smoothed low-pass") {
    MixFixture fx;
    grim::audio_set_occlusion_fn(&occlusion_fn, nullptr);
    const grim::Vec3 pos{300.0f, 0.0f, 0.0f};
    grim::PlayParams p = positional(pos, 2000.0f, grim::SoundClass::Spell);

    g_occlusion = 0.0f;
    const double clear = rendered_rms(fx, fx.tone, p, 0);
    // Occluded from the start: sound_play runs the first query itself.
    g_occlusion = 1.0f;
    g_occlusion_calls = 0;
    const double occluded = rendered_rms(fx, fx.tone, p, 0);
    CHECK(g_occlusion_calls >= 1);
    CHECK(g_last_source == pos);
    CHECK(db(occluded / clear) == doctest::Approx(-6.0).epsilon(0.05));  // within ~0.3 dB (200 Hz passes the LPF)

    // High frequencies are cut much harder than 6 dB (1.5 kHz two-pole).
    g_occlusion = 0.0f;
    double hf_clear = 0, hf_occ = 0;
    {
        const grim::VoiceHandle h = grim::sound_play(fx.white, p);
        fx.mix(4096);
        hf_clear = hf_energy(fx.mix(24000), 0);
        grim::sound_stop(h);
        fx.mix(2048);
        g_occlusion = 1.0f;
        const grim::VoiceHandle h2 = grim::sound_play(fx.white, p);
        fx.mix(4096);
        hf_occ = hf_energy(fx.mix(24000), 0);
        grim::sound_stop(h2);
        fx.mix(2048);
    }
    CHECK(hf_occ < hf_clear * 0.05);

    // Transition: clear -> occluded through audio_update, smoothed over ~100 ms.
    g_occlusion = 0.0f;
    const grim::VoiceHandle h = grim::sound_play(fx.tone, p);
    fx.mix(9600);
    g_occlusion = 1.0f;
    grim::audio_request_occlusion_update();
    fx.update();
    const Stereo out = fx.mix(4800 * 4);  // 400 ms
    const double first = rms(out, 0, 0, 960);         // 0..20 ms
    const double middle = rms(out, 0, 2160, 2640);    // ~45..55 ms (two 200 Hz periods)
    const double settled = rms(out, 0, 9600, 19200);  // 200..400 ms
    CHECK(first > middle);
    CHECK(middle > settled);
    CHECK(db(settled / clear) == doctest::Approx(-6.0).epsilon(0.05));
    CHECK(max_jump(out) < 0.02);  // no zipper/click while the filter closes
    CHECK(grim::sound_effective_gain(h) == doctest::Approx(0.5f * grim::sound_distance_gain(300.0f, 2000.0f,
                                                                                            grim::SoundClass::Spell))
                                               .epsilon(1e-3));

    // Throttled at 15 Hz: an immediate second update does not query again.
    g_occlusion_calls = 0;
    fx.update();
    CHECK(g_occlusion_calls == 0);
    // snd_occlusion 0 disables the queries.
    grim::snd_occlusion.set("0");
    grim::audio_request_occlusion_update();
    fx.update();
    CHECK(g_occlusion_calls == 0);
    grim::snd_occlusion.set("1");
    grim::audio_set_occlusion_fn(nullptr, nullptr);
}

TEST_CASE("mixer: voice stealing respects priority classes") {
    SUBCASE("a full pool of world sounds yields to an objective sound") {
        MixFixture fx(16);
        std::vector<grim::VoiceHandle> world;
        for (int i = 0; i < 16; ++i) {
            world.push_back(grim::sound_play(fx.tone, looping_2d(grim::SoundClass::World, 1)));
            REQUIRE(world.back().valid());
        }
        fx.mix(1024);
        const grim::VoiceHandle objective = grim::sound_play(fx.hi_tone, looping_2d(grim::SoundClass::Objective, 10));
        REQUIRE(objective.valid());
        CHECK(grim::sound_is_playing(objective));
        int still = 0;
        for (const grim::VoiceHandle& h : world) still += grim::sound_is_playing(h) ? 1 : 0;
        CHECK(still == 15);
        CHECK(grim::audio_stats().steals == 1);
        CHECK(grim::sound_is_playing(world[0]) == false);  // all equal: the oldest goes first
        fx.mix(1024);
        CHECK(grim::sound_effective_gain(objective) == doctest::Approx(1.0f));
    }
    SUBCASE("objective voices are never stolen") {
        MixFixture fx(16);
        for (int i = 0; i < 16; ++i) REQUIRE(grim::sound_play(fx.tone, looping_2d(grim::SoundClass::Objective)).valid());
        CHECK_FALSE(grim::sound_play(fx.hi_tone, looping_2d(grim::SoundClass::Ui, 10)).valid());
        CHECK_FALSE(grim::sound_play(fx.hi_tone, looping_2d(grim::SoundClass::Objective, 10)).valid());
        CHECK(grim::audio_stats().dropped == 2);
        CHECK(grim::audio_stats().voices_active == 16);
    }
    SUBCASE("lowest class first, then lower priority, then quietest, then oldest") {
        MixFixture fx(16);
        std::vector<grim::VoiceHandle> steps;
        for (int i = 0; i < 14; ++i) {
            grim::PlayParams p = positional({100.0f + 20.0f * static_cast<float>(i), 0.0f, 0.0f}, 1100.0f, grim::SoundClass::Footstep);
            p.priority = 8;
            steps.push_back(grim::sound_play(fx.tone, p));
            REQUIRE(steps.back().valid());
        }
        const grim::VoiceHandle world = grim::sound_play(fx.tone, looping_2d(grim::SoundClass::World, 6));
        const grim::VoiceHandle low_step = grim::sound_play(fx.tone, [] {
            grim::PlayParams p = looping_2d(grim::SoundClass::Footstep, 3);
            return p;
        }());
        REQUIRE((world.valid() && low_step.valid()));
        // A spell (rank 1, priority 9): the world voice is the lowest rank.
        const grim::VoiceHandle cast1 = grim::sound_play(fx.tone, looping_2d(grim::SoundClass::Spell, 9));
        REQUIRE(cast1.valid());
        CHECK_FALSE(grim::sound_is_playing(world));
        // Next: the priority-3 footstep goes before the priority-8 ones.
        const grim::VoiceHandle cast2 = grim::sound_play(fx.tone, looping_2d(grim::SoundClass::Spell, 9));
        REQUIRE(cast2.valid());
        CHECK_FALSE(grim::sound_is_playing(low_step));
        // A priority-8 footstep close by: steals the farthest (quietest) footstep.
        grim::PlayParams near_step = positional({50.0f, 0.0f, 0.0f}, 1100.0f, grim::SoundClass::Footstep);
        near_step.priority = 8;
        const grim::VoiceHandle near_h = grim::sound_play(fx.tone, near_step);
        REQUIRE(near_h.valid());
        CHECK_FALSE(grim::sound_is_playing(steps.back()));
        for (size_t i = 0; i + 1 < steps.size(); ++i) CHECK(grim::sound_is_playing(steps[i]));
        // A footstep quieter than every footstep it could replace is dropped.
        grim::PlayParams far_step = positional({1050.0f, 0.0f, 0.0f}, 1100.0f, grim::SoundClass::Footstep);
        far_step.priority = 8;
        CHECK_FALSE(grim::sound_play(fx.tone, far_step).valid());
        // An inaudible one-shot never steals.
        grim::PlayParams gone = positional({5000.0f, 0.0f, 0.0f}, 1100.0f, grim::SoundClass::Spell);
        gone.loop = false;
        gone.priority = 10;
        CHECK_FALSE(grim::sound_play(fx.short_tone, gone).valid());
        // Ui outranks every footstep and spell.
        CHECK(grim::sound_play(fx.tone, looping_2d(grim::SoundClass::Ui, 0)).valid());
        CHECK(grim::audio_stats().steals == 4);
        CHECK(grim::audio_stats().voices_active == 16);
    }
}

TEST_CASE("mixer: stops, steals and starts are click-free") {
    SUBCASE("stop at a waveform peak fades out over 10 ms") {
        MixFixture fx;
        const grim::VoiceHandle h = grim::sound_play(fx.hi_tone, looping_2d());
        fx.mix(4812);  // stop near a peak of the 1 kHz sine (12 frames past a period start)
        grim::sound_stop(h);
        CHECK_FALSE(grim::sound_is_playing(h));
        const Stereo out = fx.mix(2400);
        const double sine_step = 2.0 * kPi * 1000.0 / kRate * 0.9 * grim::kCenterGain;  // max natural slope
        CHECK(max_jump(out) <= sine_step * 1.05);
        CHECK(max_abs(out, 0, 32) > 0.3);       // still sounding right after the stop
        CHECK(max_abs(out, 600, 2400) == 0.0);  // silent after the fade (<= 10.7 ms)
    }
    SUBCASE("a steal fades the old voice in a tail") {
        MixFixture fx(1);
        const grim::VoiceHandle a = grim::sound_play(fx.dc, looping_2d(grim::SoundClass::World, 1));
        fx.mix(1000);
        const grim::VoiceHandle b = grim::sound_play(fx.tone, looping_2d(grim::SoundClass::Ui, 10));
        REQUIRE(b.valid());
        CHECK_FALSE(grim::sound_is_playing(a));
        const Stereo out = fx.mix(2400);
        CHECK(max_jump(out) < 0.02);
        // The DC voice is gone after its 10 ms tail: output is the tone alone.
        CHECK(rms(out, 0, 960, 2400) == doctest::Approx(0.5 / std::sqrt(2.0) * grim::kCenterGain).epsilon(0.03));
        CHECK(grim::audio_stats().tail_overflows == 0);
    }
    SUBCASE("a sound starting at a non-zero sample ramps in") {
        MixFixture fx;
        grim::sound_play(fx.dc);
        const Stereo out = fx.mix(512);
        CHECK(std::fabs(out.l(0)) < 0.01);
        CHECK(max_jump(out) < 0.01);
        CHECK(out.l(300) == doctest::Approx(0.5f * grim::kCenterGain).epsilon(1e-5));
    }
    SUBCASE("stop all fades every voice") {
        MixFixture fx;
        for (int i = 0; i < 8; ++i) grim::sound_play(fx.dc, looping_2d());
        fx.mix(1000);
        grim::sound_stop_all();
        CHECK(grim::audio_stats().voices_active == 0);
        const Stereo out = fx.mix(2400);
        CHECK(max_jump(out) < 0.05);
        CHECK(max_abs(out, 600) == 0.0);
    }
}

TEST_CASE("mixer: entity channels replace their previous sound") {
    MixFixture fx;
    grim::PlayParams p = looping_2d();
    p.entity = 7;
    p.channel = 2;
    const grim::VoiceHandle a = grim::sound_play(fx.tone, p);
    const grim::VoiceHandle b = grim::sound_play(fx.hi_tone, p);
    REQUIRE((a.valid() && b.valid()));
    CHECK_FALSE(grim::sound_is_playing(a));
    CHECK(grim::sound_is_playing(b));
    p.channel = 3;
    const grim::VoiceHandle c = grim::sound_play(fx.tone, p);
    p.channel = 0;  // channel 0: never replaces
    const grim::VoiceHandle d = grim::sound_play(fx.tone, p);
    const grim::VoiceHandle e = grim::sound_play(fx.tone, p);
    CHECK((grim::sound_is_playing(c) && grim::sound_is_playing(d) && grim::sound_is_playing(e)));
    grim::PlayParams other = looping_2d();
    other.entity = 8;
    other.channel = 2;
    const grim::VoiceHandle f = grim::sound_play(fx.tone, other);
    CHECK(grim::audio_stats().voices_active == 5);
    grim::sound_stop_entity(7);
    CHECK_FALSE(grim::sound_is_playing(b));
    CHECK_FALSE(grim::sound_is_playing(c));
    CHECK_FALSE(grim::sound_is_playing(e));
    CHECK(grim::sound_is_playing(f));
    fx.mix(2048);
    CHECK(grim::audio_stats().voices_active == 1);
}

TEST_CASE("mixer: bus volumes, focus mute and the limiter") {
    MixFixture fx;
    grim::sound_play(fx.hi_tone, looping_2d());
    fx.mix(2048);
    const double full = rms(fx.mix(4800), 0);
    CHECK(full == doctest::Approx(0.9 / std::sqrt(2.0) * grim::kCenterGain).epsilon(0.01));

    grim::snd_volume.set("0.5");
    fx.update();
    const Stereo ramp = fx.mix(4800);
    CHECK(max_jump(ramp) < 0.1);
    CHECK(rms(fx.mix(4800), 0) == doctest::Approx(full * 0.5).epsilon(0.01));

    grim::snd_sfxvolume.set("0.5");
    fx.update();
    fx.mix(4800);
    CHECK(rms(fx.mix(4800), 0) == doctest::Approx(full * 0.25).epsilon(0.01));

    grim::audio_set_focused(false);  // snd_mute_unfocused defaults to 1
    fx.update();
    fx.mix(4800);
    CHECK(max_abs(fx.mix(4800)) == 0.0);
    grim::audio_set_focused(true);
    fx.update();
    fx.mix(4800);
    CHECK(rms(fx.mix(4800), 0) == doctest::Approx(full * 0.25).epsilon(0.01));
    grim::snd_volume.set("1");
    grim::snd_sfxvolume.set("1");
    fx.update();
    grim::sound_stop_all();
    fx.mix(4800);

    // Sixteen in-phase full-scale tones: the limiter and soft clipper keep the
    // output inside [-1, 1] without NaNs.
    for (int i = 0; i < 16; ++i) {
        grim::PlayParams p = looping_2d();
        p.volume = 2.0f;
        grim::sound_play(fx.hi_tone, p);
    }
    const Stereo loud = fx.mix(48000);
    for (float v : loud.data) {
        REQUIRE(v == v);
        REQUIRE(std::fabs(v) <= 1.0f);
    }
    CHECK(max_abs(loud, 24000) > 0.85);  // still loud, just limited
}

TEST_CASE("mixer: invalid handles and parameters are harmless") {
    MixFixture fx;
    grim::sound_stop(grim::VoiceHandle{});
    grim::sound_stop(grim::VoiceHandle{0xFFFFFFFFu});
    grim::sound_set_position(grim::VoiceHandle{12345}, {1, 2, 3});
    grim::sound_set_volume(grim::VoiceHandle{77}, 1.0f);
    CHECK_FALSE(grim::sound_is_playing(grim::VoiceHandle{0x101}));
    CHECK_FALSE(grim::sound_play(grim::SoundId{9999}).valid());
    CHECK_FALSE(grim::sound_play(grim::SoundDefId{9999}).valid());

    // A stale handle never controls the voice that reused its slot.
    const grim::VoiceHandle a = grim::sound_play(fx.short_tone);
    fx.mix(6000);
    CHECK_FALSE(grim::sound_is_playing(a));
    const grim::VoiceHandle b = grim::sound_play(fx.tone, looping_2d());
    CHECK(a.value != b.value);
    grim::sound_stop(a);
    CHECK(grim::sound_is_playing(b));

    // NaN / infinite inputs are sanitised or refused.
    grim::PlayParams p = positional({std::nanf(""), 0.0f, 0.0f});
    CHECK_FALSE(grim::sound_play(fx.tone, p).valid());
    grim::PlayParams q = positional({100.0f, 0.0f, 0.0f});
    q.volume = std::nanf("");
    q.pitch = 1e30f;
    const grim::VoiceHandle h = grim::sound_play(fx.tone, q);
    REQUIRE(h.valid());
    grim::sound_set_position(h, {INFINITY, 0.0f, 0.0f});
    grim::AudioListener bad;
    bad.position = {std::nanf(""), 0.0f, 0.0f};
    bad.forward = {0.0f, 0.0f, 0.0f};
    grim::audio_update(bad);
    const Stereo out = fx.mix(4800);
    for (float v : out.data) REQUIRE(v == v);
}
