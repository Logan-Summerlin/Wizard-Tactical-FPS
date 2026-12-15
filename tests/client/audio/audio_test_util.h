// Helpers for the engine/audio tests: temporary content directories, a
// 16-bit PCM WAV writer, signal generators and analysis, and a fixture that
// brings up fs + audio on the deterministic offline null device.
#pragma once

#include <doctest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "engine/audio/audio.h"
#include "engine/core/cvar.h"
#include "engine/fs/fs.h"
#include "test_support.h"

namespace audio_test {

inline constexpr grim::u32 kRate = 48000;
inline constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

class TempDir {
public:
    explicit TempDir(const char* tag) {
        // Unique per process and call: a clock stamp plus a counter.
        static std::atomic<int> counter{0};
        const long long stamp =
            static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count() & 0xFFFFFFFFFFll);
        path_ =
            std::filesystem::temp_directory_path() / ("grim_audio_" + std::string(tag) + "_" + std::to_string(stamp) +
                                                      "_" + std::to_string(counter.fetch_add(1)));
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    std::string str() const { return path_.string(); }
    std::string file(const std::string& rel) const { return (path_ / rel).string(); }

private:
    std::filesystem::path path_;
};

inline void write_bytes(const std::string& path, const std::vector<grim::u8>& bytes) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

inline void put_u16(std::vector<grim::u8>& b, grim::u32 v) {
    b.push_back(static_cast<grim::u8>(v & 0xFF));
    b.push_back(static_cast<grim::u8>((v >> 8) & 0xFF));
}
inline void put_u32(std::vector<grim::u8>& b, grim::u32 v) {
    put_u16(b, v & 0xFFFF);
    put_u16(b, v >> 16);
}
inline void put_tag(std::vector<grim::u8>& b, const char* tag) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<grim::u8>(tag[i]));
}

// 16-bit PCM WAV image; `samples` interleaved.
inline std::vector<grim::u8> make_wav(const std::vector<grim::i16>& samples, grim::u32 channels, grim::u32 rate) {
    std::vector<grim::u8> b;
    const grim::u32 data_bytes = static_cast<grim::u32>(samples.size() * 2);
    put_tag(b, "RIFF");
    put_u32(b, 36 + data_bytes);
    put_tag(b, "WAVE");
    put_tag(b, "fmt ");
    put_u32(b, 16);
    put_u16(b, 1);  // PCM
    put_u16(b, channels);
    put_u32(b, rate);
    put_u32(b, rate * channels * 2);
    put_u16(b, channels * 2);
    put_u16(b, 16);
    put_tag(b, "data");
    put_u32(b, data_bytes);
    for (grim::i16 s : samples) put_u16(b, static_cast<grim::u16>(s));
    return b;
}

// ---------------------------------------------------------------------------
// Signals
// ---------------------------------------------------------------------------

inline grim::i16 to_i16(double v) {
    double s = std::floor(v * 32767.0 + 0.5);
    if (s > 32767.0) s = 32767.0;
    if (s < -32768.0) s = -32768.0;
    return static_cast<grim::i16>(s);
}

// Mono sine: `frames` frames at `rate`, amplitude `amp` (0..1).
inline std::vector<grim::i16> sine(grim::u32 frames, double freq, grim::u32 rate, double amp, double phase = 0.0) {
    std::vector<grim::i16> s(frames);
    for (grim::u32 i = 0; i < frames; ++i) s[i] = to_i16(amp * std::sin(2.0 * kPi * freq * i / rate + phase));
    return s;
}

// Deterministic white noise (LCG), amplitude `amp`.
inline std::vector<grim::i16> noise(grim::u32 frames, double amp, grim::u32 seed = 12345) {
    std::vector<grim::i16> s(frames);
    grim::u32 x = seed;
    for (grim::u32 i = 0; i < frames; ++i) {
        x = x * 1664525u + 1013904223u;
        const double v = (static_cast<double>(x >> 8) / 16777216.0) * 2.0 - 1.0;
        s[i] = to_i16(amp * v);
    }
    return s;
}

// Interleaved stereo buffer helpers.
struct Stereo {
    std::vector<float> data;  // interleaved
    grim::u32 frames() const { return static_cast<grim::u32>(data.size() / 2); }
    float l(grim::u32 i) const { return data[i * 2]; }
    float r(grim::u32 i) const { return data[i * 2 + 1]; }
};

inline double rms(const Stereo& s, int channel, grim::u32 begin = 0, grim::u32 end = ~0u) {
    if (end > s.frames()) end = s.frames();
    double sum = 0.0;
    for (grim::u32 i = begin; i < end; ++i) {
        const double v = s.data[i * 2 + static_cast<grim::u32>(channel)];
        sum += v * v;
    }
    return end > begin ? std::sqrt(sum / (end - begin)) : 0.0;
}

// Energy of the first difference: a crude high-frequency measure.
inline double hf_energy(const Stereo& s, int channel, grim::u32 begin = 1, grim::u32 end = ~0u) {
    if (end > s.frames()) end = s.frames();
    if (begin < 1) begin = 1;
    double sum = 0.0;
    const grim::u32 ch = static_cast<grim::u32>(channel);
    for (grim::u32 i = begin; i < end; ++i) {
        const double d = s.data[i * 2 + ch] - s.data[(i - 1) * 2 + ch];
        sum += d * d;
    }
    return sum;
}

// Largest sample-to-sample jump on either channel.
inline double max_jump(const Stereo& s, grim::u32 begin = 1, grim::u32 end = ~0u) {
    if (end > s.frames()) end = s.frames();
    if (begin < 1) begin = 1;
    double m = 0.0;
    for (grim::u32 i = begin; i < end; ++i) {
        for (grim::u32 c = 0; c < 2; ++c) {
            const double d = std::fabs(s.data[i * 2 + c] - s.data[(i - 1) * 2 + c]);
            if (d > m) m = d;
        }
    }
    return m;
}

inline double max_abs(const Stereo& s, grim::u32 begin = 0, grim::u32 end = ~0u) {
    if (end > s.frames()) end = s.frames();
    double m = 0.0;
    for (grim::u32 i = begin; i < end; ++i) {
        for (grim::u32 c = 0; c < 2; ++c) m = std::fmax(m, std::fabs(static_cast<double>(s.data[i * 2 + c])));
    }
    return m;
}

// Positive-going zero crossings of a channel.
inline int zero_crossings(const Stereo& s, int channel, grim::u32 begin, grim::u32 end) {
    if (end > s.frames()) end = s.frames();
    int n = 0;
    const grim::u32 ch = static_cast<grim::u32>(channel);
    for (grim::u32 i = begin + 1; i < end; ++i) {
        if (s.data[(i - 1) * 2 + ch] < 0.0f && s.data[i * 2 + ch] >= 0.0f) ++n;
    }
    return n;
}

inline double db(double ratio) { return 20.0 * std::log10(ratio); }

// ---------------------------------------------------------------------------
// Fixture
// ---------------------------------------------------------------------------

// Content directory with generated WAVs, fs mounted on it and audio on the
// offline null device (deterministic), all volumes at 1.
struct AudioFixture {
    TempDir dir;
    grim::AudioListener listener;

    explicit AudioFixture(const char* tag = "fx") : dir(tag) {}
    AudioFixture(const AudioFixture&) = delete;
    AudioFixture& operator=(const AudioFixture&) = delete;

    // Writes a WAV under the content directory (relative path like "sounds/x.wav").
    void add_wav(const std::string& rel, const std::vector<grim::i16>& samples, grim::u32 channels = 1,
                 grim::u32 rate = kRate) {
        write_bytes(dir.file(rel), make_wav(samples, channels, rate));
    }
    void add_text(const std::string& rel, const std::string& text) {
        write_bytes(dir.file(rel), std::vector<grim::u8>(text.begin(), text.end()));
    }

    // Mounts fs and starts audio. Call after adding files.
    void start(grim::u32 voices = 16) {
        grim::FsConfig fs_config;
        const std::string base = dir.str();
        fs_config.base_dir = base.c_str();
        REQUIRE(grim::fs_init(fs_config).ok());
        grim::snd_volume.set("1");
        grim::snd_sfxvolume.set("1");
        grim::snd_musicvolume.set("1");
        grim::snd_occlusion.set("1");
        grim::AudioConfig config;
        config.null_device = true;
        config.voices = voices;
        REQUIRE(grim::audio_init(config).ok());
        REQUIRE_FALSE(grim::audio_has_device());
        update();
    }

    ~AudioFixture() {
        grim::audio_shutdown();
        grim::fs_shutdown();
        grim::snd_volume.reset();
        grim::snd_sfxvolume.reset();
        grim::snd_musicvolume.reset();
    }

    void update() { grim::audio_update(listener); }

    Stereo mix(grim::u32 frames) {
        Stereo s;
        s.data.assign(static_cast<size_t>(frames) * 2, 0.0f);
        REQUIRE(grim::audio_mix_offline(s.data.data(), frames));
        return s;
    }

    grim::SoundId load(const std::string& rel) {
        grim::Result<grim::SoundId> r = grim::sound_try_load(rel);
        REQUIRE_MESSAGE(r.ok(), (r.ok() ? "" : r.error().message));
        return r.value();
    }
};

// RMS of a positional sine source rendered for `frames` after a settling mix.
inline double rendered_rms(AudioFixture& fx, grim::SoundId id, const grim::PlayParams& params, int channel,
                           grim::u32 settle = 2048, grim::u32 frames = 4800) {
    grim::VoiceHandle h = grim::sound_play(id, params);
    REQUIRE(h.valid());
    fx.mix(settle);
    const Stereo out = fx.mix(frames);
    grim::sound_stop(h);
    fx.mix(2048);  // let the fade finish so the next measurement starts clean
    return rms(out, channel);
}

}  // namespace audio_test
