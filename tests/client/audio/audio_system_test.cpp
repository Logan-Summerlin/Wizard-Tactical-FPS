// engine/audio system behaviour: the SPSC command queue, queue overflow, console commands, snd_restart, unloading, the
// callback thread (miniaudio's silent null backend), the realtime null device, configuration and the heap-free frame.
#include <doctest.h>

#include <thread>

#include "audio_test_util.h"
#include "engine/audio/spsc_queue.h"
#include "engine/core/cmd.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "engine/core/time.h"

using namespace audio_test;
using namespace grim;
using doctest::Approx;

namespace {

// Items of several words, so a torn or reordered item is noticed.
struct Item {
    u64 seq;
    u64 inverse;
};

template <u32 Capacity>
void check_spsc(u64 count) {
    static SpscQueue<Item, Capacity> queue;
    std::thread producer([count] {
        for (u64 i = 0; i < count;) queue.push(Item{i, ~i}) ? static_cast<void>(++i) : std::this_thread::yield();
    });
    u64 bad = 0;
    for (u64 expected = 0; expected < count;) {
        Item it{};
        if (queue.pop(&it)) {
            bad += it.seq != expected || it.inverse != ~expected ? 1 : 0;
            ++expected;
        } else {
            std::this_thread::yield();
        }
    }
    producer.join();
    Item extra{};
    CHECK(bad == 0);
    CHECK_FALSE(queue.pop(&extra));
}

// Calls audio_update like a main loop until `done` or the timeout.
template <typename Pred>
bool pump_until(const AudioFixture& fx, double timeout_s, Pred done) {
    const double start = time_seconds();
    while (time_seconds() - start < timeout_s) {
        fx.update();
        if (done()) return true;
        sleep_ms(5);
    }
    return false;
}

void run(const char* command) { cmd_execute_string(command); }

}  // namespace

TEST_CASE("audio: SpscQueue carries items intact between threads at tiny and large capacities") {
    check_spsc<2>(20000);  // full and empty on nearly every operation
    check_spsc<1024>(200000);

    SpscQueue<int, 4> small;
    for (const int v : {1, 2, 3, 4}) CHECK(small.push(v));
    CHECK_FALSE(small.push(5));
    CHECK(small.size_approx() == 4);
    int v = 0;
    CHECK((small.pop(&v) && v == 1));
    CHECK(small.push(5));
    for (const int want : {2, 3, 4, 5}) CHECK((small.pop(&v) && v == want));
    CHECK_FALSE(small.pop(&v));
}

TEST_CASE("audio: command queue overflow drops plays and defers stops and parameters") {
    const AudioFixture fx;
    PlayParams quiet = looping_2d();
    quiet.volume = 0.1f;  // keeps the limiter out of the later measurements
    u32 invalid = 0;
    for (int i = 0; i < 1500; ++i) invalid += sound_play(fx.dc, quiet).valid() ? 0u : 1u;
    CHECK((invalid > 1500 - 1024 && invalid < 600));
    const AudioStats st = audio_stats();
    CHECK((st.queue_full >= invalid && st.dropped >= invalid && st.voices_active == 16));
    CHECK(max_abs(fx.mix(1024)) <= 1.0);
    sound_stop_all();
    fx.mix(2048);
    CHECK(audio_stats().voices_active == 0);

    const VoiceHandle h = sound_play(fx.dc, looping_2d());
    fx.mix(1024);
    const auto fill_queue = [&] {
        const u64 full_before = audio_stats().queue_full;
        for (int i = 0; i < 1100; ++i) sound_set_volume(h, 1.0f);
        CHECK(audio_stats().queue_full > full_before);
    };
    fill_queue();
    sound_set_volume(h, 0.5f);  // lost to the full queue, sent again by audio_update
    fx.mix(1024);
    CHECK(fx.settled().l(500) == Approx(0.5f * 0.5f * kCenterGain).epsilon(1e-5));
    fill_queue();
    sound_stop(h);
    CHECK_FALSE(sound_is_playing(h));
    CHECK(rms(fx.mix(1024), 0, 512) > 0.3);  // the stop has not reached the mixer yet
    fx.update();
    CHECK(max_abs(fx.mix(2048), 700) == 0.0);
}

TEST_CASE("audio: console commands, snd_restart and unloading") {
    const AudioFixture fx;
    fx.add_text("sounds/defs.gdf", "sound \"sys/dc\" { file \"sounds/dc.wav\" loop true audible 0 class ui }\n");
    REQUIRE(sound_defs_load("sounds/defs.gdf").ok());
    struct Case {
        const char* command;
        u32 voices;
    };
    for (const Case& c :
         {Case{"play sys/dc", 1}, Case{"play sounds/noise", 2}, Case{"play noise.wav", 3},
          Case{"play no/such/sound", 3}, Case{"snd_list", 3}, Case{"snd_stats", 3}, Case{"stopsound", 0}}) {
        CAPTURE(c.command);
        run(c.command);
        CHECK(audio_stats().voices_active == c.voices);
        fx.mix(1024);
    }
    run("music music/track.wav");
    CHECK(music_is_playing());

    // A restart stops voices and keeps sounds, definitions and streams.
    const u32 sounds = sound_count();
    sound_play(fx.dc, looping_2d());
    fx.mix(1024);
    run("snd_restart");
    CHECK((audio_initialized() && sound_count() == sounds && sound_def_count() == 1));
    CHECK(audio_stats().voices_active == 0);
    CHECK(music_is_playing());
    run("music stop");
    CHECK_FALSE(music_is_playing());

    const auto dc_level = [&] { return fx.settled().l(500) / (0.5f * kCenterGain); };
    sound_play(sound_def_find("sys/dc"));
    CHECK(dc_level() == Approx(1.0).epsilon(1e-5));
    sound_unload_all();  // the mixer no longer references freed PCM
    CHECK((sound_count() == 0 && audio_stats().voices_active == 0));
    CHECK(max_abs(fx.mix(1024)) == 0.0);
    CHECK_FALSE(sound_def_get(sound_def_find("sys/dc"))->sound.valid());
    sound_defs_precache();
    CHECK(sound_play(sound_def_find("sys/dc")).valid());
    CHECK(dc_level() == Approx(1.0).epsilon(1e-5));
}

TEST_CASE("audio device: playback, streaming, churn, unloading and restart on a callback thread") {
    AudioConfig config;
    config.use_null_backend = true;
    config.voices = 16;
    config.period_ms = 10;
    AudioFixture fx(config);
    if (!audio_has_device()) {
        MESSAGE("miniaudio null backend unavailable; device path not exercised");
        return;
    }
    float dummy[16];
    CHECK_FALSE(audio_mix_offline(dummy, 8));
    REQUIRE(music_play("music/track.wav", true).ok());

    const double t0 = time_seconds();
    const VoiceHandle h = sound_play(fx.tone);  // 100 ms, in about real time
    CHECK(pump_until(fx, 10.0, [&] { return !sound_is_playing(h); }));
    CHECK(time_seconds() - t0 >= 0.08);
    const AudioStats st = audio_stats();
    CHECK((st.device && st.callbacks > 3 && st.mix_ms_avg > 0.0f && st.last_callback_frames > 0));
    PlayParams half = looping_2d();
    half.volume = 0.5f;
    const VoiceHandle loop = sound_play(fx.dc, half);
    CHECK(pump_until(fx, 10.0, [&] { return sound_effective_gain(loop) == Approx(0.5f); }));

    // The whole main-thread API against the running callback (ThreadSanitizer builds watch this).
    Rng rng(77);
    VoiceHandle voices[32];
    for (int i = 0; i < 3000; ++i) {
        const auto k = [&] { return rng.next_below(32); };
        PlayParams p = PlayParams::at({rng.range_f32(-1500.0f, 1500.0f), rng.range_f32(-1500.0f, 1500.0f), 0.0f});
        p.loop = rng.next_bool();
        p.sound_class = static_cast<SoundClass>(rng.range_i32(0, 5));
        p.pitch = rng.range_f32(0.5f, 2.0f);
        p.volume = 0.05f;
        voices[k()] = sound_play(rng.next_bool() ? fx.white : fx.tone, p);
        sound_set_position(voices[k()], {rng.range_f32(-500, 500), 0, 0});
        sound_set_volume(voices[k()], rng.range_f32(0.0f, 0.1f));
        if (i % 3 == 0) sound_stop(voices[k()]);
        if (i % 1000 == 500) sound_stop_all();
        if (i % 100 != 0) continue;
        fx.listener.position = Vec3(static_cast<float>(i % 700), 0.0f, 0.0f);
        fx.update();
        (void)sound_effective_gain(voices[k()]);
        sleep_ms(2);
    }
    fx.update();
    CHECK(audio_stats().voices_active <= 16);
    CHECK(music_is_playing());

    sound_unload_all();
    CHECK((sound_count() == 0 && audio_stats().voices_active == 0));
    REQUIRE(audio_restart().ok());
    CHECK(audio_has_device());
    CHECK(music_is_playing());
    const VoiceHandle again = sound_play(fx.load("sounds/tone.wav"));
    CHECK(again.valid());
    CHECK(pump_until(fx, 10.0, [&] { return !sound_is_playing(again); }));
}

TEST_CASE("audio: the realtime null device advances voices and music with wall-clock time") {
    AudioConfig config = offline_config();
    config.null_device_realtime = true;
    const AudioFixture fx(config);
    const double start = time_seconds();
    const VoiceHandle h = sound_play(fx.tone, PlayParams::at({100.0f, 0.0f, 0.0f}));  // 100 ms, as the track
    REQUIRE(music_play("music/track.wav", false).ok());
    CHECK((sound_is_playing(h) && music_is_playing()));
    CHECK(pump_until(fx, 10.0, [&] { return !sound_is_playing(h) && !music_is_playing(); }));
    CHECK(time_seconds() - start >= 0.095);
    CHECK(audio_stats().callbacks > 0);
}

TEST_CASE("audio: init validates its configuration, falls back without a device; calls after shutdown are no-ops") {
    AudioConfig config = offline_config(1000);
    config.sample_rate = 100;
    CHECK_FALSE(audio_init(config).ok());
    CHECK_FALSE(audio_initialized());
    config.sample_rate = kRate;
    config.channels = 6;
    REQUIRE(audio_init(config).ok());
    CHECK((audio_config().voices == kAudioMaxVoices && audio_config().channels == 2));

    AudioConfig real;  // asks for a real device and the default voices; never fails hard
    REQUIRE(audio_init(real).ok());
    CHECK(audio_config().voices == static_cast<u32>(snd_voices.i()));
    CHECK(audio_config().null_device == !audio_has_device());
    audio_shutdown();
    CHECK_FALSE(audio_initialized());
    CHECK_FALSE(sound_play(SoundId{1}).valid());
    audio_update(AudioListener());
    CHECK_FALSE(music_play("music/x.ogg").ok());
    CHECK_FALSE(sound_try_load("sounds/tone.wav").ok());
}

TEST_CASE("audio: per-frame calls never touch the heap") {
    AudioFixture fx;
    std::filesystem::copy_file(grim_test::source_path(kOggFile), fx.dir / "music/sine.ogg");
    REQUIRE(music_play("music/sine.ogg", true).ok());  // Vorbis decoder: allocates at open only
    audio_set_occlusion_fn([](Vec3, Vec3, void*) { return 0.5f; }, nullptr);
    fx.update();
    fx.mix(4096);
    mem_begin_frame();
    for (int frame = 0; frame < 120; ++frame) {
        const float f = static_cast<float>(frame);
        PlayParams p = PlayParams::at({100.0f + f, 50.0f, 0.0f});
        p.loop = (frame % 3) == 0;
        const VoiceHandle h = sound_play(fx.tone, p);
        sound_set_position(h, {200.0f, -50.0f, 10.0f});
        sound_set_volume(h, 0.7f);
        if (frame % 5 == 0) sound_stop(h);
        fx.listener = audio_listener_from_angles({0.0f, 0.0f, 0.0f}, Angles(0.0f, f * 3.0f, 0.0f));
        audio_request_occlusion_update();
        fx.update();
        float block[800 * 2];
        REQUIRE(audio_mix_offline(block, 800));
    }
    CHECK(mem_frame_alloc_count() == 0);
    CHECK(audio_stats().stream_underruns == 0);
    audio_set_occlusion_fn(nullptr, nullptr);
}
