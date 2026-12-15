// engine/audio system behaviour: the SPSC command queue (threaded), queue
// overflow handling, console commands, snd_restart, unloading, the realtime
// null device and the fallback when no output device can be opened.
#include <doctest.h>

#include <chrono>
#include <thread>

#include "audio_test_util.h"
#include "engine/audio/spsc_queue.h"
#include "engine/core/cmd.h"
#include "engine/core/time.h"

using namespace audio_test;

namespace {

grim::PlayParams loop2d(float volume = 1.0f) {
    grim::PlayParams p;
    p.loop = true;
    p.volume = volume;
    return p;
}

struct SysFixture : AudioFixture {
    grim::SoundId dc;
    grim::SoundId tone;
    explicit SysFixture(grim::u32 voices = 16) : AudioFixture("sys") {
        add_wav("sounds/dc.wav", std::vector<grim::i16>(4800, 16384));
        add_wav("sounds/tone.wav", sine(4800, 1000.0, kRate, 0.5));
        add_wav("sounds/long.wav", sine(48000, 1000.0, kRate, 0.5));
        add_wav("music/track.wav", sine(4800, 480.0, kRate, 0.5), 1, kRate);
        add_text("sounds/defs.gdf",
                 "sound \"sys/dc\"   { file \"sounds/dc.wav\"  loop true  audible 0  class ui  priority 10 }\n"
                 "sound \"sys/tone\" { file \"sounds/tone.wav\" audible 800 class spell priority 9 }\n");
        start(voices);
        dc = load("sounds/dc.wav");
        tone = load("sounds/tone.wav");
    }
};

}  // namespace

TEST_CASE("audio: SpscQueue keeps order under a concurrent producer and consumer") {
    static grim::SpscQueue<grim::u64, 256> queue;
    queue.reset();
    constexpr grim::u64 kCount = 1000000;
    std::thread producer([] {
        for (grim::u64 i = 0; i < kCount;) {
            if (queue.push(i)) {
                ++i;
            } else {
                std::this_thread::yield();
            }
        }
    });
    grim::u64 expected = 0;
    bool in_order = true;
    while (expected < kCount) {
        grim::u64 v = 0;
        if (queue.pop(&v)) {
            if (v != expected) in_order = false;
            ++expected;
        } else {
            std::this_thread::yield();
        }
    }
    producer.join();
    CHECK(in_order);
    grim::u64 dummy = 0;
    CHECK_FALSE(queue.pop(&dummy));

    // Single-threaded capacity semantics.
    grim::SpscQueue<int, 4> small;
    CHECK(small.push(1));
    CHECK(small.push(2));
    CHECK(small.push(3));
    CHECK(small.push(4));
    CHECK_FALSE(small.push(5));
    CHECK(small.size_approx() == 4);
    int v = 0;
    CHECK((small.pop(&v) && v == 1));
    CHECK(small.push(5));
    for (int want : {2, 3, 4, 5}) CHECK((small.pop(&v) && v == want));
    CHECK_FALSE(small.pop(&v));
}

TEST_CASE("audio: command queue overflow drops plays and defers stops and parameters") {
    SysFixture fx;
    // Nothing drains the queue until we mix: flood it. (Quiet voices, so the
    // output limiter - 200 ms release - stays out of the later measurements.)
    int valid = 0, invalid = 0;
    for (int i = 0; i < 1500; ++i) {
        const grim::VoiceHandle h = grim::sound_play(fx.dc, loop2d(0.1f));
        (h.valid() ? valid : invalid) += 1;
    }
    CHECK(valid > 900);
    CHECK(valid < 1024);
    CHECK(invalid > 400);
    grim::AudioStats st = grim::audio_stats();
    CHECK(st.queue_full >= static_cast<grim::u64>(invalid));
    CHECK(st.dropped >= static_cast<grim::u64>(invalid));
    CHECK(st.voices_active == 16);

    // Draining brings everything back.
    Stereo out = fx.mix(1024);
    for (float s : out.data) REQUIRE(std::fabs(s) <= 1.0f);
    grim::sound_stop_all();
    fx.mix(2048);
    CHECK(grim::audio_stats().voices_active == 0);
    const grim::VoiceHandle h = grim::sound_play(fx.dc, loop2d());
    REQUIRE(h.valid());
    fx.mix(1024);

    // Fill the queue with parameter updates, then stop: the stop is deferred
    // to the next audio_update instead of being lost.
    const grim::u64 full_before = grim::audio_stats().queue_full;
    for (int i = 0; i < 1100; ++i) grim::sound_set_volume(h, 1.0f);
    CHECK(grim::audio_stats().queue_full > full_before);
    grim::sound_stop(h);
    CHECK_FALSE(grim::sound_is_playing(h));
    out = fx.mix(1024);  // drains the queue; the stop has not reached the mixer yet
    CHECK(rms(out, 0, 512) > 0.3);
    fx.update();        // retries the stop
    out = fx.mix(2048);
    CHECK(max_abs(out, 700) == 0.0);

    // Deferred parameters: volume set while the queue is full arrives later.
    const grim::VoiceHandle h2 = grim::sound_play(fx.dc, loop2d());
    fx.mix(1024);
    for (int i = 0; i < 1100; ++i) grim::sound_set_volume(h2, 1.0f);
    grim::sound_set_volume(h2, 0.5f);  // lost to the full queue, marked dirty
    fx.mix(1024);
    fx.update();
    fx.mix(1024);
    out = fx.mix(1024);
    CHECK(out.l(500) == doctest::Approx(0.5f * 0.5f * grim::kCenterGain).epsilon(1e-5));
}

TEST_CASE("audio: console commands") {
    SysFixture fx;
    REQUIRE(grim::sound_defs_load("sounds/defs.gdf").ok());
    grim::cmd_execute_string("play sys/dc");
    CHECK(grim::audio_stats().voices_active == 1);
    grim::cmd_execute_string("play sounds/long");  // a file: sounds/long.wav
    CHECK(grim::audio_stats().voices_active == 2);
    grim::cmd_execute_string("play long.wav");  // under sounds/
    CHECK(grim::audio_stats().voices_active == 3);
    grim::cmd_execute_string("play no/such/sound");
    CHECK(grim::audio_stats().voices_active == 3);
    fx.mix(1024);
    grim::cmd_execute_string("snd_list");
    grim::cmd_execute_string("snd_stats");
    grim::cmd_execute_string("stopsound");
    CHECK(grim::audio_stats().voices_active == 0);
    grim::cmd_execute_string("music music/track.wav");
    CHECK(grim::music_is_playing());
    grim::cmd_execute_string("music stop");
    CHECK_FALSE(grim::music_is_playing());

    // snd_restart keeps sounds and definitions; voices stop; audio still works.
    const grim::u32 sounds = grim::sound_count();
    grim::sound_play(fx.dc, loop2d());
    REQUIRE(grim::music_play("music/track.wav", true).ok());
    fx.mix(1024);
    grim::cmd_execute_string("snd_restart");
    CHECK(grim::audio_initialized());
    CHECK(grim::sound_count() == sounds);
    CHECK(grim::sound_def_count() == 2);
    CHECK(grim::audio_stats().voices_active == 0);
    CHECK(grim::music_is_playing());  // streams survive a restart
    fx.update();
    grim::music_stop(0.0f);
    grim::sound_play(grim::sound_def_find("sys/dc"));
    const Stereo out = fx.mix(2048);
    CHECK(out.l(1500) == doctest::Approx(0.5f * grim::kCenterGain).epsilon(1e-5));
}

TEST_CASE("audio: unloading sounds is synchronised with the mixer") {
    SysFixture fx;
    REQUIRE(grim::sound_defs_load("sounds/defs.gdf").ok());
    for (int i = 0; i < 8; ++i) grim::sound_play(fx.dc, loop2d(0.2f));
    fx.mix(512);
    grim::sound_unload_all();
    CHECK(grim::sound_count() == 0);
    CHECK(grim::audio_stats().voices_active == 0);
    CHECK_FALSE(grim::sound_def_get(grim::sound_def_find("sys/dc"))->sound.valid());
    CHECK(max_abs(fx.mix(1024)) == 0.0);  // the mixer no longer references freed PCM
    grim::sound_defs_precache();
    CHECK(grim::sound_def_get(grim::sound_def_find("sys/dc"))->sound.valid());
    CHECK(grim::sound_play(grim::sound_def_find("sys/dc")).valid());
    CHECK(fx.mix(1024).l(500) == doctest::Approx(0.5f * grim::kCenterGain).epsilon(1e-5));
}

TEST_CASE("audio: the realtime null device advances voices with wall-clock time") {
    AudioFixture fx("realtime");
    fx.add_wav("sounds/long.wav", sine(48000, 1000.0, kRate, 0.5));  // 1 s
    grim::FsConfig fs_config;
    const std::string base = fx.dir.str();
    fs_config.base_dir = base.c_str();
    REQUIRE(grim::fs_init(fs_config).ok());
    grim::AudioConfig config;
    config.null_device = true;
    config.null_device_realtime = true;
    REQUIRE(grim::audio_init(config).ok());
    const grim::SoundId id = fx.load("sounds/long.wav");
    fx.update();
    const double start = grim::time_seconds();
    const grim::VoiceHandle h = grim::sound_play(id);
    REQUIRE(h.valid());
    fx.update();
    grim::sleep_ms(100);
    fx.update();
    if (grim::time_seconds() - start < 0.9) CHECK(grim::sound_is_playing(h));
    double finished_at = -1.0;
    while (grim::time_seconds() - start < 5.0) {
        grim::sleep_ms(20);
        fx.update();
        if (!grim::sound_is_playing(h)) {
            finished_at = grim::time_seconds() - start;
            break;
        }
    }
    CHECK(finished_at >= 0.95);
    CHECK(finished_at < 5.0);
    CHECK(grim::audio_stats().callbacks > 0);
}

TEST_CASE("audio: without an output device audio_init falls back and keeps working") {
    AudioFixture fx("fallback");
    fx.add_wav("sounds/tone.wav", sine(4800, 1000.0, kRate, 0.5));
    grim::FsConfig fs_config;
    const std::string base = fx.dir.str();
    fs_config.base_dir = base.c_str();
    REQUIRE(grim::fs_init(fs_config).ok());
    grim::AudioConfig config;  // asks for a real device
    config.voices = 8;
    REQUIRE(grim::audio_init(config).ok());  // never fails hard
    const grim::SoundId id = fx.load("sounds/tone.wav");
    const grim::VoiceHandle h = grim::sound_play(id);
    CHECK(h.valid());
    fx.update();
    if (grim::audio_has_device()) {
        MESSAGE("an output device is available; exercised the device path");
        grim::f32 dummy[16];
        CHECK_FALSE(grim::audio_mix_offline(dummy, 8));  // offline mixing is refused with a device
        grim::sleep_ms(50);
        fx.update();
        CHECK(grim::audio_stats().callbacks > 0);
    } else {
        CHECK(grim::audio_config().null_device);
        CHECK(grim::audio_stats().voice_capacity == 8);
    }
    grim::cmd_execute_string("snd_stats");
    grim::audio_shutdown();
    CHECK_FALSE(grim::audio_initialized());
    // Calls after shutdown are harmless no-ops.
    CHECK_FALSE(grim::sound_play(id).valid());
    grim::audio_update(grim::AudioListener());
    CHECK_FALSE(grim::music_play("music/x.ogg").ok());
    CHECK_FALSE(grim::sound_try_load("sounds/tone.wav").ok());
}

TEST_CASE("audio: init validates its configuration") {
    grim::AudioConfig bad;
    bad.null_device = true;
    bad.sample_rate = 100;
    CHECK_FALSE(grim::audio_init(bad).ok());
    CHECK_FALSE(grim::audio_initialized());

    grim::AudioConfig cfg;
    cfg.null_device = true;
    cfg.voices = 1000;  // clamped
    cfg.channels = 6;   // only stereo
    REQUIRE(grim::audio_init(cfg).ok());
    CHECK(grim::audio_config().voices == grim::kAudioMaxVoices);
    CHECK(grim::audio_config().channels == 2);
    // Re-init replaces the previous instance.
    cfg.voices = 0;  // snd_voices
    REQUIRE(grim::audio_init(cfg).ok());
    CHECK(grim::audio_config().voices == static_cast<grim::u32>(grim::snd_voices.i()));
    grim::audio_shutdown();
}
