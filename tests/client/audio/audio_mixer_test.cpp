// engine/audio mixer on the offline null device: 2D playback, looping, pitch, distance attenuation, panning, the rear
// low-pass, occlusion, voice stealing, click-free stops and steals, entity channels, bus volumes and the limiter.
#include <doctest.h>

#include "audio_test_util.h"
#include "engine/core/math_angles.h"

using namespace audio_test;
using namespace grim;
using doctest::Approx;

namespace {

PlayParams positional(Vec3 pos, float radius = 1000.0f, SoundClass cls = SoundClass::World, int priority = -1) {
    PlayParams p = looping_2d(cls, priority);
    p.position = pos;
    p.positional = true;
    p.radius = radius;
    return p;
}

struct Occlusion {
    float amount = 0.0f;
    int calls = 0;
    Vec3 source;
};

float occlusion_fn(Vec3, Vec3 source, void* user) {
    Occlusion& o = *static_cast<Occlusion*>(user);
    o.source = source;
    ++o.calls;
    return o.amount;
}

}  // namespace

TEST_CASE("mixer: 2D playback is sample-exact after the start ramp; one-shots end") {
    const AudioFixture fx;
    const std::vector<i16> pcm = sine(4800, 1000.0, kRate, 0.9);
    PlayParams p;
    p.volume = 0.5f;
    const VoiceHandle h = sound_play(fx.hi, p);
    CHECK(sound_is_playing(h));
    const Stereo out = fx.mix(5800);
    const float gain = 0.5f * kCenterGain * kSampleScale;
    for (u32 i = 0; i < 64; ++i) CHECK(std::fabs(out.l(i)) <= std::fabs(pcm[i] * gain) + 1e-6f);
    for (u32 i = 64; i < 4800; ++i) {
        REQUIRE(out.l(i) == Approx(pcm[i] * gain).epsilon(1e-6));
        REQUIRE(out.r(i) == out.l(i));
    }
    CHECK(max_abs(out, 4800) == 0.0);
    CHECK_FALSE(sound_is_playing(h));
    CHECK(sound_effective_gain(h) == 0.0f);
    CHECK(audio_stats().voices_active == 0);
}

TEST_CASE("mixer: a loop wraps exactly at its length") {
    const AudioFixture fx;
    std::vector<i16> ramp(100);
    for (size_t i = 0; i < 100; ++i) ramp[i] = static_cast<i16>(static_cast<int>(i) * 300 - 15000);
    const std::vector<u8> wav = make_wav(ramp, 1, kRate);
    const VoiceHandle h = sound_play(sound_load_memory("ramp", wav.data(), wav.size()).value(), looping_2d());
    const Stereo out = fx.mix(1000);
    for (u32 i = 100; i < 1000; ++i) {
        REQUIRE(out.l(i) == Approx(ramp[i % 100] * kSampleScale * kCenterGain).epsilon(1e-6));
    }
    CHECK(sound_is_playing(h));
}

TEST_CASE("mixer: pitch resamples with linear interpolation") {
    const AudioFixture fx;
    PlayParams p;
    p.pitch = 2.0f;
    const VoiceHandle fast = sound_play(fx.hi, p);  // 4800 source frames: 2400 at 2x
    CHECK(frequency(fx.mix(2000), 0, 100, 2000) == Approx(2000.0).epsilon(0.03));
    CHECK(sound_is_playing(fast));
    fx.mix(1000);
    CHECK_FALSE(sound_is_playing(fast));

    p.pitch = 0.5f;
    const VoiceHandle slow = sound_play(fx.hi, p);
    const Stereo out = fx.mix(9000);
    CHECK(sound_is_playing(slow));
    CHECK(frequency(out, 0, 200, 9000) == Approx(500.0).epsilon(0.03));
    CHECK(rms(out, 0, 200, 9000) == Approx(sine_rms(0.9) * kCenterGain).epsilon(0.02));
    fx.mix(1000);
    CHECK_FALSE(sound_is_playing(slow));
}

TEST_CASE("mixer: distance attenuation is monotonic and zero beyond the radius") {
    for (int c = 0; c < static_cast<int>(SoundClass::Count); ++c) {
        const SoundClass cls = static_cast<SoundClass>(c);
        float prev = 1.0f;
        for (int d = 0; d <= 1100; d += 5) {
            const float g = sound_distance_gain(static_cast<float>(d), 1100.0f, cls);
            CHECK((g <= prev && g >= 0.0f));
            prev = g;
        }
        CHECK(sound_distance_gain(0.0f, 1100.0f, cls) == 1.0f);
        CHECK(sound_distance_gain(1099.0f, 1100.0f, cls) < 1e-4f);  // smooth approach to zero
        CHECK(sound_distance_gain(1100.0f, 1100.0f, cls) == 0.0f);
        CHECK(sound_distance_gain(5000.0f, 1100.0f, cls) == 0.0f);
        CHECK(sound_distance_gain(500.0f, 0.0f, cls) == 1.0f);  // radius 0 = 2D
    }
    // At the same radius spells carry further than footsteps.
    CHECK(sound_distance_gain(600.0f, 1100.0f, SoundClass::Spell) >
          sound_distance_gain(600.0f, 1100.0f, SoundClass::Footstep));

    const AudioFixture fx;
    for (const float d : {0.0f, 32.0f, 250.0f, 600.0f, 950.0f}) {
        const double want = sine_rms(0.5) * kCenterGain * sound_distance_gain(d, 1000.0f, SoundClass::World);
        CHECK(rms(fx.render(fx.tone, positional({d, 0.0f, 0.0f})), 0) == Approx(want).epsilon(0.02).scale(1e-3));
    }
    // At the radius: exactly silent (a virtual voice, still "playing").
    const VoiceHandle h = sound_play(fx.tone, positional({1000.0f, 0.0f, 0.0f}));
    CHECK(max_abs(fx.mix(4800)) == 0.0);
    CHECK(sound_is_playing(h));
    CHECK(sound_effective_gain(h) == 0.0f);
}

TEST_CASE("mixer: equal-power panning follows the listener frame") {
    AudioFixture fx;
    double left = 0.0, right = 0.0;
    const auto measure = [&](Vec3 pos) {
        const Stereo out = fx.render(fx.tone, positional(pos));
        left = rms(out, 0);
        right = rms(out, 1);
        return left * left + right * right;
    };
    const double power = measure({200.0f, 0.0f, 0.0f});  // in front of a listener facing +X
    CHECK(left == Approx(right).epsilon(1e-4));
    CHECK(measure({0.0f, -200.0f, 0.0f}) == Approx(power).epsilon(0.01));
    CHECK(right > 10.0 * left);
    CHECK(measure({0.0f, 200.0f, 0.0f}) == Approx(power).epsilon(0.01));
    CHECK(left > 10.0 * right);
    CHECK(measure({141.42f, -141.42f, 0.0f}) == Approx(power).epsilon(0.01));
    CHECK(right > left);

    fx.listener = audio_listener_from_angles({0.0f, 0.0f, 0.0f}, Angles(0.0f, 90.0f, 0.0f));  // facing +Y
    measure({200.0f, 0.0f, 0.0f});
    CHECK(right > 10.0 * left);

    // Moving a playing source across the head swaps the channels without a click.
    fx.listener = AudioListener();
    fx.update();
    const VoiceHandle h = sound_play(fx.tone, positional({0.0f, -200.0f, 0.0f}));
    fx.mix(2048);
    sound_set_position(h, {0.0f, 200.0f, 0.0f});
    const Stereo out = fx.mix(4800);
    CHECK(rms(out, 0, 512) > 10.0 * rms(out, 1, 512));
    CHECK(max_jump(out) < 0.02);
}

TEST_CASE("mixer: sources behind the listener lose high frequencies") {
    const AudioFixture fx;
    const Stereo front = fx.render(fx.white, positional({200.0f, 0.0f, 0.0f}), 24000);
    const Stereo back = fx.render(fx.white, positional({-200.0f, 0.0f, 0.0f}), 24000);
    const Stereo side = fx.render(fx.white, positional({0.0f, 200.0f, 0.0f}), 24000);
    CHECK(hf_energy(back) < 0.5 * hf_energy(front));
    CHECK(rms(back, 0) < rms(front, 0));
    CHECK(rms(back, 0) > 0.3 * rms(front, 0));  // a tone-colour cue, not a volume cut
    // Side sources are not filtered: the same high-frequency content per unit of level.
    const auto brightness = [](const Stereo& s) { return hf_energy(s) / (rms(s, 0) * rms(s, 0)); };
    CHECK(brightness(side) == Approx(brightness(front)).epsilon(0.05));
    CHECK(rms(fx.render(fx.tone, positional({-200.0f, 0.0f, 0.0f})), 0) ==
          Approx(rms(fx.render(fx.tone, positional({200.0f, 0.0f, 0.0f})), 0)).epsilon(0.02));  // 200 Hz passes
}

TEST_CASE("mixer: occlusion attenuates by 6 dB with a smoothed low-pass") {
    const AudioFixture fx;
    Occlusion occlusion;
    audio_set_occlusion_fn(&occlusion_fn, &occlusion);
    const PlayParams p = positional({300.0f, 0.0f, 0.0f}, 2000.0f, SoundClass::Spell);
    const double clear = rms(fx.render(fx.tone, p), 0);
    const double hf_clear = hf_energy(fx.render(fx.white, p));
    const auto level_db = [&](double level) { return 20.0 * std::log10(level / clear); };
    const auto minus_6db = Approx(-6.0).epsilon(0.05);

    // Occluded from the start: sound_play runs the first query itself.
    occlusion.amount = 1.0f;
    occlusion.calls = 0;
    CHECK(level_db(rms(fx.render(fx.tone, p), 0)) == minus_6db);
    CHECK(occlusion.calls >= 1);
    CHECK(occlusion.source == p.position);
    CHECK(hf_energy(fx.render(fx.white, p)) < hf_clear * 0.05);

    // Clear -> occluded through audio_update, smoothed over ~100 ms.
    occlusion.amount = 0.0f;
    const VoiceHandle h = sound_play(fx.tone, p);
    fx.mix(9600);
    occlusion.amount = 1.0f;
    audio_request_occlusion_update();
    fx.update();
    const Stereo out = fx.mix(19200);
    const double middle = rms(out, 0, 2160, 2640);  // ~45..55 ms
    CHECK(rms(out, 0, 0, 960) > middle);
    CHECK(middle > rms(out, 0, 9600));
    CHECK(level_db(rms(out, 0, 9600)) == minus_6db);
    CHECK(max_jump(out) < 0.02);
    CHECK(sound_effective_gain(h) ==
          Approx(0.5f * sound_distance_gain(300.0f, 2000.0f, SoundClass::Spell)).epsilon(1e-3));

    occlusion.calls = 0;
    fx.update();  // throttled at 15 Hz
    CHECK(occlusion.calls == 0);
    snd_occlusion.set("0");  // disables the queries
    audio_request_occlusion_update();
    fx.update();
    CHECK(occlusion.calls == 0);
    snd_occlusion.reset();
    audio_set_occlusion_fn(nullptr, nullptr);
}

TEST_CASE("mixer: voice stealing takes the lowest class, then priority, then the quietest, then the oldest") {
    const AudioFixture fx;  // 16 voices
    const auto footstep = [&](float distance) {
        return sound_play(fx.tone, positional({distance, 0.0f, 0.0f}, 1100.0f, SoundClass::Footstep, 8));
    };
    std::vector<VoiceHandle> steps;
    for (int i = 0; i < 13; ++i) steps.push_back(footstep(100.0f + 20.0f * static_cast<float>(i)));
    const VoiceHandle old_world = sound_play(fx.tone, looping_2d(SoundClass::World, 6));
    const VoiceHandle new_world = sound_play(fx.tone, looping_2d(SoundClass::World, 6));
    const VoiceHandle low_step = sound_play(fx.tone, looping_2d(SoundClass::Footstep, 3));
    REQUIRE(audio_stats().voices_active == 16);
    for (const VoiceHandle victim : {old_world, new_world, low_step}) {
        CHECK(sound_is_playing(victim));
        CHECK(sound_play(fx.tone, looping_2d(SoundClass::Spell, 9)).valid());
        CHECK_FALSE(sound_is_playing(victim));
    }
    CHECK(footstep(50.0f).valid());  // close by: replaces the farthest footstep
    CHECK_FALSE(sound_is_playing(steps.back()));
    for (size_t i = 0; i + 1 < steps.size(); ++i) CHECK(sound_is_playing(steps[i]));
    CHECK_FALSE(footstep(1050.0f).valid());  // quieter than every footstep it could replace

    PlayParams inaudible = positional({5000.0f, 0.0f, 0.0f}, 1100.0f, SoundClass::Spell, 10);
    inaudible.loop = false;
    CHECK_FALSE(sound_play(fx.tone, inaudible).valid());
    CHECK(sound_play(fx.tone, looping_2d(SoundClass::Ui, 0)).valid());  // outranks footsteps and spells
    CHECK(audio_stats().steals == 5);
    CHECK(audio_stats().voices_active == 16);

    // Objective voices replace anything and are never stolen.
    for (int i = 0; i < 16; ++i) REQUIRE(sound_play(fx.tone, looping_2d(SoundClass::Objective)).valid());
    const u64 dropped = audio_stats().dropped;
    CHECK_FALSE(sound_play(fx.tone, looping_2d(SoundClass::Ui, 10)).valid());
    CHECK_FALSE(sound_play(fx.tone, looping_2d(SoundClass::Objective, 10)).valid());
    CHECK(audio_stats().dropped == dropped + 2);
}

TEST_CASE("mixer: stops, steals and starts are click-free") {
    SUBCASE("stop at a waveform peak fades out over 10 ms") {
        const AudioFixture fx;
        const VoiceHandle h = sound_play(fx.hi, looping_2d());
        fx.mix(4812);  // 12 frames past a period start: a peak of the 1 kHz sine
        sound_stop(h);
        CHECK_FALSE(sound_is_playing(h));
        const Stereo out = fx.mix(2400);
        CHECK(max_jump(out) <= 1.05 * kTau * 1000.0 / kRate * 0.9 * kCenterGain);  // the sine's own slope
        CHECK(max_abs(out, 0, 32) > 0.3);
        CHECK(max_abs(out, 600) == 0.0);
    }
    SUBCASE("a steal fades the old voice in a tail") {
        const AudioFixture fx(offline_config(1));
        const VoiceHandle a = sound_play(fx.dc, looping_2d(SoundClass::World, 1));
        fx.mix(1000);
        CHECK(sound_play(fx.tone, looping_2d(SoundClass::Ui, 10)).valid());
        CHECK_FALSE(sound_is_playing(a));
        const Stereo out = fx.mix(2400);
        CHECK(max_jump(out) < 0.02);
        CHECK(rms(out, 0, 960) == Approx(sine_rms(0.5) * kCenterGain).epsilon(0.03));  // the tone alone
        CHECK(audio_stats().tail_overflows == 0);
    }
    SUBCASE("a sound starting at a non-zero sample ramps in; stop all fades every voice") {
        const AudioFixture fx;
        sound_play(fx.dc, looping_2d());
        Stereo out = fx.mix(512);
        CHECK(std::fabs(out.l(0)) < 0.01);
        CHECK(max_jump(out) < 0.01);
        CHECK(out.l(300) == Approx(0.5f * kCenterGain).epsilon(1e-5));
        for (int i = 0; i < 7; ++i) sound_play(fx.dc, looping_2d());
        fx.mix(1000);
        sound_stop_all();
        CHECK(audio_stats().voices_active == 0);
        out = fx.mix(2400);
        CHECK(max_jump(out) < 0.05);
        CHECK(max_abs(out, 600) == 0.0);
    }
}

TEST_CASE("mixer: entity channels replace their previous sound") {
    const AudioFixture fx;
    const auto play = [&](u32 entity, i32 channel) {
        PlayParams p = looping_2d();
        p.entity = entity;
        p.channel = channel;
        return sound_play(fx.tone, p);
    };
    const VoiceHandle first = play(7, 2);
    const VoiceHandle second = play(7, 2);
    CHECK_FALSE(sound_is_playing(first));
    // Another channel or entity, and channel 0, never replace.
    for (const VoiceHandle h : {second, play(7, 3), play(7, 0), play(7, 0), play(8, 2)}) CHECK(sound_is_playing(h));
    CHECK(audio_stats().voices_active == 5);
}

TEST_CASE("mixer: bus volumes, focus mute and the limiter") {
    const AudioFixture fx;
    sound_play(fx.hi, looping_2d());
    const double full = rms(fx.settled(), 0);
    CHECK(full == Approx(sine_rms(0.9) * kCenterGain).epsilon(0.01));
    snd_volume.set("0.5");
    fx.update();
    CHECK(max_jump(fx.mix(4800)) < 0.1);
    CHECK(rms(fx.settled(), 0) == Approx(full * 0.5).epsilon(0.01));
    snd_sfxvolume.set("0.5");
    CHECK(rms(fx.settled(), 0) == Approx(full * 0.25).epsilon(0.01));
    audio_set_focused(false);  // snd_mute_unfocused defaults to 1
    CHECK(max_abs(fx.settled()) == 0.0);
    audio_set_focused(true);
    CHECK(rms(fx.settled(), 0) == Approx(full * 0.25).epsilon(0.01));

    // In-phase full-scale tones: the limiter and soft clipper keep the output inside [-1, 1] without NaNs.
    snd_volume.set("1");
    snd_sfxvolume.set("1");
    PlayParams loud = looping_2d();
    loud.volume = 2.0f;
    for (int i = 0; i < 15; ++i) sound_play(fx.hi, loud);
    const Stereo out = fx.settled(48000);
    for (const float v : out.data) REQUIRE(std::fabs(v) <= 1.0f);
    CHECK(max_abs(out, 24000) > 0.85);  // still loud, just limited
}

TEST_CASE("mixer: invalid handles and parameters are harmless") {
    const AudioFixture fx;
    sound_stop(VoiceHandle{});
    sound_stop(VoiceHandle{0xFFFFFFFFu});
    sound_set_position(VoiceHandle{12345}, {1, 2, 3});
    sound_set_volume(VoiceHandle{77}, 1.0f);
    CHECK_FALSE(sound_is_playing(VoiceHandle{0x101}));
    CHECK_FALSE(sound_play(SoundId{9999}).valid());
    CHECK_FALSE(sound_play(SoundDefId{9999}).valid());

    // A stale handle never controls the voice that reused its slot.
    const VoiceHandle a = sound_play(fx.tone);
    fx.mix(6000);
    const VoiceHandle b = sound_play(fx.tone, looping_2d());
    sound_stop(a);
    CHECK_FALSE(sound_is_playing(a));
    CHECK(sound_is_playing(b));

    // NaN / infinite inputs are sanitised or refused.
    CHECK_FALSE(sound_play(fx.tone, positional({std::nanf(""), 0.0f, 0.0f})).valid());
    PlayParams p = positional({100.0f, 0.0f, 0.0f});
    p.volume = std::nanf("");
    p.pitch = 1e30f;
    const VoiceHandle h = sound_play(fx.tone, p);
    REQUIRE(h.valid());
    sound_set_position(h, {INFINITY, 0.0f, 0.0f});
    AudioListener bad;
    bad.position = {std::nanf(""), 0.0f, 0.0f};
    bad.forward = {0.0f, 0.0f, 0.0f};
    audio_update(bad);
    for (const float v : fx.mix(4800).data) REQUIRE_FALSE(std::isnan(v));
}
