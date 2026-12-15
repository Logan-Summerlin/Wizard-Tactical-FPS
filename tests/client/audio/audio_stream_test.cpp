// engine/audio streams: music loop seam, non-looping end, Ogg Vorbis with
// resampling, track switches and stops without clicks or underruns, and the
// ambience stream on the sfx bus.
#include <doctest.h>

#include <filesystem>

#include "audio_test_util.h"

using namespace audio_test;

namespace {

constexpr grim::u32 kTrackFrames = 4800;  // 100 ms

// Stereo track: left 480 Hz sine (period 100), right 960 Hz cosine (period 50):
// whole periods, so the loop seam is continuous.
std::vector<grim::i16> stereo_track(double amp_l = 0.5, double amp_r = 0.4) {
    std::vector<grim::i16> s;
    s.reserve(kTrackFrames * 2);
    for (grim::u32 i = 0; i < kTrackFrames; ++i) {
        s.push_back(to_i16(amp_l * std::sin(2.0 * kPi * 480.0 * i / kRate)));
        s.push_back(to_i16(amp_r * std::cos(2.0 * kPi * 960.0 * i / kRate)));
    }
    return s;
}

struct StreamFixture : AudioFixture {
    std::vector<grim::i16> track = stereo_track();
    StreamFixture() : AudioFixture("stream") {
        add_wav("music/track.wav", track, 2, kRate);
        add_wav("music/other.wav", stereo_track(0.3, 0.3), 2, kRate);
        add_wav("music/mono.wav", sine(kTrackFrames, 480.0, kRate, 0.5), 1, kRate);
        const std::filesystem::path ogg = grim_test::source_path("tests/client/audio/data/sine441_stereo.ogg");
        std::filesystem::create_directories(dir.file("music"));
        std::filesystem::copy_file(ogg, dir.file("music/sine.ogg"));
        add_wav("sounds/beep.wav", sine(kTrackFrames, 1000.0, kRate, 0.5), 1, kRate);
        start();
    }
    float left(grim::u32 frame) const {
        return static_cast<float>(track[(frame % kTrackFrames) * 2]) * (1.0f / 32768.0f);
    }
    float right(grim::u32 frame) const {
        return static_cast<float>(track[(frame % kTrackFrames) * 2 + 1]) * (1.0f / 32768.0f);
    }
};

}  // namespace

TEST_CASE("stream: looping music is sample-exact across the loop seam") {
    StreamFixture fx;
    REQUIRE(grim::music_play("music/track.wav", true).ok());
    CHECK(grim::music_is_playing());
    // 1 s = 10 loops, rendered in uneven chunks (the stream is refilled between them).
    Stereo out;
    for (grim::u32 chunk : {700u, 4096u, 333u, 9000u, 33871u}) {
        const Stereo part = fx.mix(chunk);
        out.data.insert(out.data.end(), part.data.begin(), part.data.end());
    }
    REQUIRE(out.frames() == 48000);
    // 5 ms fade-in, then the exact source on both channels, wrapping every 4800 frames.
    for (grim::u32 i = 256; i < out.frames(); ++i) {
        REQUIRE(out.l(i) == fx.left(i));
        REQUIRE(out.r(i) == fx.right(i));
    }
    CHECK(max_jump(out) < 2.0 * kPi * 960.0 / kRate * 0.4 + 1e-3);
    CHECK(grim::music_is_playing());
    CHECK(grim::audio_stats().stream_underruns == 0);

    // Volume: per-stream and the music bus multiply.
    grim::music_set_volume(0.5f);
    grim::snd_musicvolume.set("0.5");
    fx.update();
    fx.mix(4800);
    const Stereo quiet = fx.mix(4800);
    CHECK(rms(quiet, 0) == doctest::Approx(0.5 / std::sqrt(2.0) * 0.25).epsilon(0.01));
    // The sfx bus does not touch music.
    grim::snd_sfxvolume.set("0");
    fx.update();
    fx.mix(4800);
    CHECK(rms(fx.mix(4800), 0) == doctest::Approx(0.5 / std::sqrt(2.0) * 0.25).epsilon(0.01));
}

TEST_CASE("stream: a non-looping track ends and reports it") {
    StreamFixture fx;
    REQUIRE(grim::music_play("music/track.wav", false).ok());
    Stereo out = fx.mix(4000);
    CHECK(grim::music_is_playing());
    out = fx.mix(2000);
    CHECK_FALSE(grim::music_is_playing());
    CHECK(max_abs(out, 900) == 0.0);  // 4800 frames played, then silence
    CHECK(grim::audio_stats().stream_underruns == 0);
    // Mono files are played on both channels.
    REQUIRE(grim::music_play("music/mono.wav", false).ok());
    out = fx.mix(4000);
    CHECK(rms(out, 0, 300) == doctest::Approx(rms(out, 1, 300)).epsilon(1e-6));
    CHECK(rms(out, 0, 300) > 0.2);
}

TEST_CASE("stream: Ogg Vorbis music is decoded and resampled while streaming") {
    StreamFixture fx;
    REQUIRE(grim::music_play("music/sine.ogg", true).ok());
    Stereo out;
    for (int i = 0; i < 12; ++i) {  // 1.2 s in 100 ms steps, refilled like audio_update would
        fx.update();
        const Stereo part = fx.mix(4800);
        out.data.insert(out.data.end(), part.data.begin(), part.data.end());
    }
    // 0.5 s file looping: 441 Hz throughout, at the encoded level.
    CHECK(zero_crossings(out, 0, 1000, 57000) == doctest::Approx(441.0 * 56000.0 / 48000.0).epsilon(0.02));
    CHECK(rms(out, 0, 1000, 57000) == doctest::Approx(0.5 / std::sqrt(2.0)).epsilon(0.1));
    CHECK(grim::audio_stats().stream_underruns == 0);
    CHECK(grim::mem_stats(grim::MemTag::AudioStream).current > 0);
}

TEST_CASE("stream: switching tracks and stopping are click-free and never starve") {
    StreamFixture fx;
    REQUIRE(grim::music_play("music/track.wav", true).ok());
    fx.mix(9600);
    fx.update();
    REQUIRE(grim::music_play("music/other.wav", true).ok());  // crossfade: 10 ms out, 5 ms in
    Stereo out = fx.mix(9600);
    CHECK(max_jump(out) < 0.06);
    CHECK(grim::audio_stats().stream_underruns == 0);
    // After the switch: the new track's level (0.3 amplitude on the left).
    CHECK(rms(out, 0, 4800) == doctest::Approx(0.3 / std::sqrt(2.0)).epsilon(0.02));
    CHECK(grim::music_is_playing());

    grim::music_stop(0.05f);
    CHECK_FALSE(grim::music_is_playing());
    out = fx.mix(9600);
    CHECK(max_jump(out) < 0.06);
    CHECK(max_abs(out, 2400 + 64) == 0.0);  // 50 ms fade, then silence

    // Restart after a stop; stop with zero fade still ramps within a block.
    REQUIRE(grim::music_play("music/track.wav", true).ok());
    fx.mix(4800);
    grim::music_stop(0.0f);
    out = fx.mix(1024);
    CHECK(max_abs(out, 128) == 0.0);
    CHECK(grim::audio_stats().stream_underruns == 0);

    // Errors: missing or undecodable files leave the current stream alone.
    REQUIRE(grim::music_play("music/track.wav", true).ok());
    CHECK_FALSE(grim::music_play("music/missing.ogg").ok());
    fx.add_text("music/bad.ogg", "not an ogg file at all");
    CHECK_FALSE(grim::music_play("music/bad.ogg").ok());
    CHECK(grim::music_is_playing());
    fx.mix(4800);
    CHECK(rms(fx.mix(4800), 0) > 0.3);
}

TEST_CASE("stream: ambience plays on the sfx bus next to music and sound effects") {
    StreamFixture fx;
    REQUIRE(grim::ambience_play("music/other.wav", true).ok());
    CHECK(grim::ambience_is_playing());
    CHECK_FALSE(grim::music_is_playing());
    fx.mix(4800);
    const double alone = rms(fx.mix(4800), 0);
    CHECK(alone == doctest::Approx(0.3 / std::sqrt(2.0)).epsilon(0.02));
    grim::snd_musicvolume.set("0");
    fx.update();
    fx.mix(4800);
    CHECK(rms(fx.mix(4800), 0) == doctest::Approx(alone).epsilon(0.01));
    grim::snd_sfxvolume.set("0.5");
    fx.update();
    fx.mix(4800);
    CHECK(rms(fx.mix(4800), 0) == doctest::Approx(alone * 0.5).epsilon(0.01));
    grim::ambience_set_volume(0.0f);
    fx.update();
    fx.mix(4800);
    CHECK(max_abs(fx.mix(4800)) == 0.0);
    grim::ambience_stop();
    CHECK_FALSE(grim::ambience_is_playing());
}
