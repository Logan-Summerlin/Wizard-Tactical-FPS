// engine/audio music streams on the offline null device: the loop seam, a non-looping end, Ogg Vorbis with resampling,
// track switches and stops without clicks or underruns.
#include <doctest.h>

#include "audio_test_util.h"

using namespace audio_test;
using namespace grim;
using doctest::Approx;

namespace {

constexpr u32 kTrackFrames = 4800;

// Stereo track of whole periods (left 480 Hz sine, right 960 Hz cosine), so its loop seam is continuous.
std::vector<i16> stereo_track(double amp_l, double amp_r) {
    std::vector<i16> s;
    for (u32 i = 0; i < kTrackFrames; ++i) {
        s.push_back(to_i16(amp_l * std::sin(kTau * 480.0 * i / kRate)));
        s.push_back(to_i16(amp_r * std::cos(kTau * 960.0 * i / kRate)));
    }
    return s;
}

struct StreamFixture : AudioFixture {
    const std::vector<i16> track = stereo_track(0.5, 0.4);
    StreamFixture() {
        add_wav("music/stereo.wav", track, 2);
        add_wav("music/other.wav", stereo_track(0.3, 0.3), 2);
        std::filesystem::copy_file(grim_test::source_path(kOggFile), dir / "music/sine.ogg");
    }
    StreamFixture(const StreamFixture&) = delete;
    StreamFixture& operator=(const StreamFixture&) = delete;
    // Every stream test ends without the mixer ever having run dry.
    ~StreamFixture() { CHECK(audio_stats().stream_underruns == 0); }
};

}  // namespace

TEST_CASE("stream: looping music is sample-exact across the loop seam") {
    const StreamFixture fx;
    REQUIRE(music_play("music/stereo.wav", true).ok());
    // 10 loops, rendered in uneven chunks (the stream is refilled between them), after a 5 ms fade-in.
    u32 frame = 0;
    for (const u32 chunk : {256u, 444u, 4096u, 333u, 9000u, 33871u}) {
        const Stereo out = fx.mix(chunk);
        for (u32 i = 0; i < chunk && frame > 0; ++i) {
            const u32 source = (frame + i) % kTrackFrames * 2;
            REQUIRE(out.l(i) == static_cast<float>(fx.track[source]) * kSampleScale);
            REQUIRE(out.r(i) == static_cast<float>(fx.track[source + 1]) * kSampleScale);
        }
        frame += chunk;
    }
    CHECK(music_is_playing());

    snd_musicvolume.set("0.5");
    snd_sfxvolume.set("0");  // does not touch music
    CHECK(rms(fx.settled(), 0) == Approx(sine_rms(0.5) * 0.5).epsilon(0.01));
}

TEST_CASE("stream: a non-looping track ends; mono files play on both channels") {
    const StreamFixture fx;
    REQUIRE(music_play("music/track.wav", false).ok());
    const Stereo out = fx.mix(4000);
    CHECK(music_is_playing());
    CHECK(rms(out, 0, 300) == Approx(rms(out, 1, 300)).epsilon(1e-6));
    CHECK(rms(out, 0, 300) > 0.2);
    CHECK(max_abs(fx.mix(2000), 900) == 0.0);  // 4800 frames played, then silence
    CHECK_FALSE(music_is_playing());
}

TEST_CASE("stream: Ogg Vorbis music is decoded and resampled while streaming") {
    const StreamFixture fx;
    REQUIRE(music_play("music/sine.ogg", true).ok());
    fx.mix(1000);
    for (int i = 0; i < 11; ++i) {  // more than two loops of the 0.5 s file, refilled as audio_update would
        fx.update();
        const Stereo out = fx.mix(4800);
        CHECK(frequency(out, 0, 0, 4800) == Approx(441.0).epsilon(0.03));
        CHECK(rms(out, 0) == Approx(sine_rms(0.5)).epsilon(0.1));
    }
}

TEST_CASE("stream: switching tracks and stopping are click-free") {
    const StreamFixture fx;
    REQUIRE(music_play("music/stereo.wav", true).ok());
    fx.mix(9600);
    fx.update();
    REQUIRE(music_play("music/other.wav", true).ok());  // crossfade: 10 ms out, 5 ms in
    Stereo out = fx.mix(9600);
    CHECK(max_jump(out) < 0.06);
    CHECK(rms(out, 0, 4800) == Approx(sine_rms(0.3)).epsilon(0.02));

    music_stop(0.05f);
    CHECK_FALSE(music_is_playing());
    out = fx.mix(9600);
    CHECK(max_jump(out) < 0.06);
    CHECK(max_abs(out, 2400 + 64) == 0.0);

    REQUIRE(music_play("music/stereo.wav", true).ok());
    fx.mix(4800);
    music_stop(0.0f);  // still ramps within a block
    CHECK(max_abs(fx.mix(1024), 128) == 0.0);

    // A fade longer than what the ring holds (0.34 s) is heard to its end.
    REQUIRE(music_play("music/stereo.wav", true).ok());
    fx.mix(4800);
    fx.update();
    music_stop(1.0f);
    for (int tenth = 0; tenth < 10; ++tenth) {
        CAPTURE(tenth);
        const f64 level = sine_rms(0.5) * (0.95 - 0.1 * tenth);
        CHECK(rms(fx.mix(4800), 0) == Approx(level).epsilon(0.15));
        fx.update();
    }
    CHECK(max_abs(fx.mix(4800), 64) == 0.0);

    // Missing or undecodable files leave the current stream alone.
    REQUIRE(music_play("music/stereo.wav", true).ok());
    CHECK_FALSE(music_play("music/missing.ogg").ok());
    fx.add_text("music/bad.ogg", "not an ogg file at all");
    CHECK_FALSE(music_play("music/bad.ogg").ok());
    CHECK(music_is_playing());
    CHECK(rms(fx.settled(), 0) > 0.3);
}
