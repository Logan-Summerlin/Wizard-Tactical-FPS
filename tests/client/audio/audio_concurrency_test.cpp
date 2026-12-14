// Concurrency stress tests for engine/audio, written for ThreadSanitizer
// (linux-tsan preset) and checked in every build:
//   * SpscQueue with a multi-word payload (torn or reordered items are
//     detected by a per-item checksum and sequence numbers), including a tiny
//     capacity so the full/empty edges are crossed constantly;
//   * the main-thread API (play, stop, parameters, listener, music) churning
//     against the realtime null device, whose mixer runs on its own thread.
#include <doctest.h>

#include <atomic>
#include <thread>

#include "audio_test_util.h"
#include "engine/audio/spsc_queue.h"
#include "engine/core/time.h"

using namespace audio_test;

namespace {

struct Item {
    grim::u64 seq;
    grim::u64 inverse;  // ~seq
    grim::u32 words[6];  // seq-derived
};

Item make_item(grim::u64 seq) {
    Item it;
    it.seq = seq;
    it.inverse = ~seq;
    for (grim::u32 k = 0; k < 6; ++k) it.words[k] = static_cast<grim::u32>(seq * 2654435761u + k);
    return it;
}

bool item_ok(const Item& it, grim::u64 expected_seq) {
    if (it.seq != expected_seq || it.inverse != ~expected_seq) return false;
    for (grim::u32 k = 0; k < 6; ++k) {
        if (it.words[k] != static_cast<grim::u32>(expected_seq * 2654435761u + k)) return false;
    }
    return true;
}

template <grim::u32 Capacity>
bool run_spsc(grim::u64 count) {
    static grim::SpscQueue<Item, Capacity> queue;
    queue.reset();
    std::thread producer([count] {
        for (grim::u64 i = 0; i < count;) {
            if (queue.push(make_item(i))) {
                ++i;
            } else {
                std::this_thread::yield();
            }
        }
    });
    bool ok = true;
    grim::u64 expected = 0;
    while (expected < count) {
        Item it;
        if (queue.pop(&it)) {
            ok &= item_ok(it, expected);
            ++expected;
        } else {
            std::this_thread::yield();
        }
    }
    producer.join();
    Item extra;
    return ok && !queue.pop(&extra) && queue.size_approx() == 0;
}

}  // namespace

TEST_CASE("audio stress: SpscQueue carries multi-word items intact at tiny and large capacities") {
    CHECK(run_spsc<2>(20000));     // full and empty on nearly every operation
    CHECK(run_spsc<8>(50000));
    CHECK(run_spsc<1024>(200000));
}

TEST_CASE("audio stress: main-thread API churn against the realtime mixer thread") {
    AudioFixture fx("churn");
    fx.add_wav("sounds/tone.wav", sine(4800, 440.0, kRate, 0.5));
    fx.add_wav("sounds/long.wav", sine(48000, 220.0, kRate, 0.5));
    fx.add_wav("music/track.wav", sine(96000, 330.0, kRate, 0.3), 1, kRate);
    grim::FsConfig fs_config;
    const std::string base = fx.dir.str();
    fs_config.base_dir = base.c_str();
    REQUIRE(grim::fs_init(fs_config).ok());
    grim::AudioConfig config;
    config.null_device = true;
    config.null_device_realtime = true;  // the mixer runs on its own thread at wall-clock pace
    config.voices = 16;
    REQUIRE(grim::audio_init(config).ok());
    const grim::SoundId tone = fx.load("sounds/tone.wav");
    const grim::SoundId long_sound = fx.load("sounds/long.wav");
    REQUIRE(grim::music_play("music/track.wav", true).ok());

    // Wait until the mixer thread is running so the churn below always overlaps
    // it. This is a liveness wait with a generous timeout, not a time budget.
    const double wait_start = grim::time_seconds();
    while (grim::audio_stats().callbacks == 0 && grim::time_seconds() - wait_start < 10.0) {
        fx.update();
        grim::sleep_ms(1);
    }
    REQUIRE(grim::audio_stats().callbacks > 0);

    // A fixed number of frames, not a wall-clock duration: sleep_ms(1) lasts
    // about 15.6 ms on Windows, so a timed loop runs far fewer frames there.
    // 240 frames reach every branch, including the frame % 240 music toggle.
    constexpr int kFrames = 240;
    grim::VoiceHandle voices[8];
    for (int frame = 0; frame < kFrames; ++frame) {
        const int k = frame % 8;
        switch (frame % 5) {
            case 0: {
                grim::PlayParams p = grim::PlayParams::at(grim::Vec3(static_cast<float>(k * 64), 0.0f, 0.0f));
                p.loop = (k % 2) == 0;
                voices[k] = grim::sound_play(k % 3 == 0 ? long_sound : tone, p);
                break;
            }
            case 1:
                grim::sound_set_position(voices[k], grim::Vec3(0.0f, static_cast<float>(frame % 200), 0.0f));
                grim::sound_set_volume(voices[k], 0.25f + 0.1f * static_cast<float>(k));
                break;
            case 2: grim::sound_set_pitch(voices[k], 0.5f + 0.25f * static_cast<float>(k % 4)); break;
            case 3: grim::sound_stop(voices[k]); break;
            default:
                if (frame % 50 == 4) grim::sound_stop_all();
                if (frame % 120 == 4) grim::music_set_volume(frame % 240 == 4 ? 0.5f : 1.0f);
                break;
        }
        // Listener moves every frame; audio_update publishes it to the mixer.
        fx.listener.position = grim::Vec3(static_cast<float>(frame % 100), 0.0f, 0.0f);
        fx.update();
        (void)grim::sound_effective_gain(voices[k]);  // reads what the mixer published
        (void)grim::sound_is_playing(voices[(k + 3) % 8]);
        if (frame % 4 == 0) grim::sleep_ms(1);  // let the mixer thread interleave
    }
    grim::music_stop(0.0f);
    grim::sound_stop_all();
    fx.update();
    CHECK(grim::audio_stats().callbacks > 0);
}
