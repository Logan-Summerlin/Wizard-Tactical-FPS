// engine/audio on a real callback thread (miniaudio's silent null backend):
// the device path that CI cannot otherwise exercise without hardware. Also
// the zero-allocation guarantee of per-frame calls and a mixer throughput
// measurement.
#include <doctest.h>

#include <chrono>
#include <thread>

#include "audio_test_util.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "engine/core/time.h"

using namespace audio_test;

namespace {

struct DeviceContent : AudioFixture {
    DeviceContent() : AudioFixture("device") {
        add_wav("sounds/tone.wav", sine(4800, 1000.0, kRate, 0.5));  // 100 ms
        add_wav("sounds/dc.wav", std::vector<grim::i16>(4800, 16384));
        add_wav("sounds/noise.wav", noise(48000, 0.3));
        add_wav("music/track.wav", sine(4800, 480.0, kRate, 0.5), 1, kRate);
        grim::FsConfig fs_config;
        const std::string base = dir.str();
        fs_config.base_dir = base.c_str();
        REQUIRE(grim::fs_init(fs_config).ok());
        grim::snd_volume.set("1");
        grim::snd_sfxvolume.set("1");
        grim::snd_musicvolume.set("1");
    }
    // Pumps audio_update like a 100+ fps main loop until `done` or the timeout.
    template <typename Pred>
    bool pump_until(Pred done, double timeout_s) {
        const double start = grim::time_seconds();
        while (grim::time_seconds() - start < timeout_s) {
            update();
            if (done()) return true;
            grim::sleep_ms(5);
        }
        update();
        return done();
    }
};

grim::PlayParams loop2d(float volume = 1.0f) {
    grim::PlayParams p;
    p.loop = true;
    p.volume = volume;
    return p;
}

}  // namespace

TEST_CASE("device: playback, streaming, sync and restart on a callback thread") {
    DeviceContent fx;
    grim::AudioConfig config;
    config.use_null_backend = true;
    config.voices = 16;
    config.period_ms = 10;
    REQUIRE(grim::audio_init(config).ok());
    if (!grim::audio_has_device()) {
        MESSAGE("miniaudio null backend unavailable; device path not exercised");
        return;
    }
    const grim::SoundId tone = fx.load("sounds/tone.wav");
    const grim::SoundId dc = fx.load("sounds/dc.wav");
    const grim::SoundId white = fx.load("sounds/noise.wav");
    float dummy[16];
    CHECK_FALSE(grim::audio_mix_offline(dummy, 8));

    // A 100 ms one-shot finishes in about real time.
    const double t0 = grim::time_seconds();
    const grim::VoiceHandle h = grim::sound_play(tone);
    REQUIRE(h.valid());
    CHECK(fx.pump_until([&] { return !grim::sound_is_playing(h); }, 3.0));
    CHECK(grim::time_seconds() - t0 >= 0.08);
    grim::AudioStats st = grim::audio_stats();
    CHECK(st.device);
    CHECK(st.callbacks > 3);
    CHECK(st.mix_ms_avg > 0.0f);
    CHECK(st.last_callback_frames > 0);

    // Published effective gain of a looping voice.
    const grim::VoiceHandle loop = grim::sound_play(dc, loop2d(0.5f));
    CHECK(fx.pump_until([&] { return grim::sound_effective_gain(loop) > 0.49f; }, 2.0));
    CHECK(grim::sound_effective_gain(loop) == doctest::Approx(0.5f));
    grim::sound_stop(loop);

    // Music streams without underruns while the main loop keeps refilling.
    REQUIRE(grim::music_play("music/track.wav", true).ok());
    fx.pump_until([] { return false; }, 0.4);
    CHECK(grim::music_is_playing());
    CHECK(grim::audio_stats().stream_underruns == 0);

    // Command churn from the main thread while the callback consumes.
    grim::Rng rng(77);
    std::vector<grim::VoiceHandle> live;
    for (int i = 0; i < 3000; ++i) {
        grim::PlayParams p =
            grim::PlayParams::at({rng.range_f32(-1500.0f, 1500.0f), rng.range_f32(-1500.0f, 1500.0f), 0.0f});
        p.loop = rng.next_bool();
        p.sound_class = static_cast<grim::SoundClass>(rng.range_i32(0, 5));
        p.pitch = rng.range_f32(0.5f, 2.0f);
        p.volume = 0.05f;
        const grim::VoiceHandle v = grim::sound_play(rng.next_bool() ? white : tone, p);
        if (v.valid()) live.push_back(v);
        if (!live.empty()) {
            const grim::VoiceHandle pick =
                live[static_cast<size_t>(rng.range_i32(0, static_cast<grim::i32>(live.size()) - 1))];
            switch (rng.range_i32(0, 3)) {
                case 0: grim::sound_stop(pick); break;
                case 1: grim::sound_set_position(pick, {rng.range_f32(-500, 500), 0, 0}); break;
                case 2: grim::sound_set_volume(pick, rng.range_f32(0.0f, 0.1f)); break;
                default: grim::sound_set_pitch(pick, rng.range_f32(0.5f, 2.0f)); break;
            }
        }
        if (i % 100 == 0) {
            fx.update();
            grim::sleep_ms(2);
        }
    }
    fx.update();
    CHECK(grim::audio_stats().voices_active <= 16);

    // Unloading is fenced against the running callback.
    grim::sound_unload_all();
    CHECK(grim::sound_count() == 0);
    CHECK(grim::audio_stats().voices_active == 0);
    CHECK(grim::audio_has_device());

    // snd_restart re-opens the device; streams continue, sounds reload.
    REQUIRE(grim::audio_restart().ok());
    CHECK(grim::audio_has_device());
    CHECK(grim::music_is_playing());
    const grim::SoundId tone2 = fx.load("sounds/tone.wav");
    const grim::VoiceHandle h2 = grim::sound_play(tone2);
    CHECK(h2.valid());
    CHECK(fx.pump_until([&] { return !grim::sound_is_playing(h2); }, 3.0));
    grim::music_stop(0.05f);
    grim::audio_shutdown();
    CHECK_FALSE(grim::audio_has_device());
}

TEST_CASE("audio: per-frame calls never touch the heap") {
    AudioFixture fx("steady");
    fx.add_wav("sounds/tone.wav", sine(4800, 1000.0, kRate, 0.5));
    fx.add_wav("music/track.wav", sine(48000, 480.0, kRate, 0.5), 1, kRate);
    const std::string ogg = grim_test::source_path("tests/client/audio/data/sine441_stereo.ogg");
    std::filesystem::create_directories(fx.dir.file("music"));
    std::filesystem::copy_file(ogg, fx.dir.file("music/sine.ogg"));
    fx.start();
    const grim::SoundId tone = fx.load("sounds/tone.wav");
    REQUIRE(grim::music_play("music/sine.ogg", true).ok());  // Vorbis decoder: allocates at open only
    REQUIRE(grim::ambience_play("music/track.wav", true).ok());
    grim::audio_set_occlusion_fn([](grim::Vec3, grim::Vec3, void*) { return 0.5f; }, nullptr);
    fx.update();
    fx.mix(4096);

    grim::mem_begin_frame();
    for (int frame = 0; frame < 120; ++frame) {
        grim::PlayParams p = grim::PlayParams::at({100.0f + static_cast<float>(frame), 50.0f, 0.0f});
        p.loop = (frame % 3) == 0;
        const grim::VoiceHandle h = grim::sound_play(tone, p);
        grim::sound_set_position(h, {200.0f, -50.0f, 10.0f});
        grim::sound_set_volume(h, 0.7f);
        if (frame % 5 == 0) grim::sound_stop(h);
        fx.listener = grim::audio_listener_from_angles({0.0f, 0.0f, 0.0f},
                                                       grim::Angles(0.0f, static_cast<float>(frame) * 3.0f, 0.0f));
        grim::audio_request_occlusion_update();
        fx.update();
        float block[800 * 2];
        REQUIRE(grim::audio_mix_offline(block, 800));
    }
    CHECK(grim::mem_frame_alloc_count() == 0);
    CHECK(grim::audio_stats().stream_underruns == 0);
    grim::audio_set_occlusion_fn(nullptr, nullptr);
}

TEST_CASE("audio: mixer throughput with a full pool of spatialised voices") {
    AudioFixture fx("perf");
    fx.add_wav("sounds/noise.wav", noise(48000, 0.3));
    fx.start(48);
    const grim::SoundId white = fx.load("sounds/noise.wav");
    grim::audio_set_occlusion_fn([](grim::Vec3, grim::Vec3, void*) { return 0.3f; }, nullptr);
    grim::Rng rng(5);
    for (int i = 0; i < 48; ++i) {
        grim::PlayParams p = grim::PlayParams::at({rng.range_f32(-800, 800), rng.range_f32(-800, 800), 0.0f});
        p.radius = 2000.0f;
        p.loop = true;
        p.volume = 0.05f;
        p.pitch = (i % 4 == 0) ? 1.1f : 1.0f;
        REQUIRE(grim::sound_play(white, p).valid());
    }
    fx.update();
    std::vector<float> out(48000 * 2);
    const double t0 = grim::time_seconds();
    REQUIRE(grim::audio_mix_offline(out.data(), 48000));  // 1 s of audio
    const double ms = (grim::time_seconds() - t0) * 1000.0;
    MESSAGE("mixer: 48 positional voices, 1 s of 48 kHz stereo in " << ms << " ms (" << ms / 100.0
                                                                    << " ms per 10 ms period)");
    CHECK(grim::audio_stats().mixer_voices == 48);
    CHECK(ms < 1000.0);  // faster than real time even in sanitizer builds
    grim::audio_set_occlusion_fn(nullptr, nullptr);
}
