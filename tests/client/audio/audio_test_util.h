// Helpers for the engine/audio tests: a temporary content directory, a 16-bit PCM WAV writer, signal generators and
// analysis, and a fixture that brings up fs + audio on the deterministic offline null device.
#pragma once

#include <doctest.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "engine/audio/audio.h"
#include "engine/core/cvar.h"
#include "engine/fs/fs.h"
#include "test_support.h"

namespace audio_test {

using grim::i16;
using grim::u32;
using grim::u8;

inline constexpr u32 kRate = 48000;
inline constexpr double kTau = 6.283185307179586;
inline constexpr float kSampleScale = 1.0f / 32768.0f;
inline constexpr const char* kOggFile = "tests/client/audio/data/sine441_stereo.ogg";  // 0.5 s, 441 Hz, amplitude 0.5

// 16-bit PCM WAV image; `samples` interleaved.
inline std::vector<u8> make_wav(const std::vector<i16>& samples, u32 channels, u32 rate) {
    std::vector<u8> b;
    const auto put = [&b](u32 v, int bytes) {
        for (int i = 0; i < bytes; ++i) b.push_back(static_cast<u8>(v >> (8 * i)));
    };
    const auto tag = [&b](const char* t) { b.insert(b.end(), t, t + 4); };
    const u32 data_bytes = static_cast<u32>(samples.size() * 2);
    tag("RIFF");
    put(36 + data_bytes, 4);
    tag("WAVE");
    tag("fmt ");
    put(16, 4);
    put(1, 2);  // PCM
    put(channels, 2);
    put(rate, 4);
    put(rate * channels * 2, 4);
    put(channels * 2, 2);
    put(16, 2);
    tag("data");
    put(data_bytes, 4);
    for (const i16 s : samples) put(static_cast<grim::u16>(s), 2);
    return b;
}

inline i16 to_i16(double v) { return static_cast<i16>(std::floor(v * 32767.0 + 0.5)); }

// Mono sine: amplitude `amp` (0..1).
inline std::vector<i16> sine(u32 frames, double freq, u32 rate, double amp) {
    std::vector<i16> s(frames);
    for (u32 i = 0; i < frames; ++i) s[i] = to_i16(amp * std::sin(kTau * freq * i / rate));
    return s;
}

// Deterministic white noise (LCG), amplitude `amp`.
inline std::vector<i16> noise(u32 frames, double amp) {
    std::vector<i16> s(frames);
    u32 x = 12345;
    for (i16& v : s) {
        x = x * 1664525u + 1013904223u;
        v = to_i16(amp * ((static_cast<double>(x >> 8) / 16777216.0) * 2.0 - 1.0));
    }
    return s;
}

// Interleaved stereo output and its analysis over the frames [begin, end).
struct Stereo {
    std::vector<float> data;
    u32 frames() const { return static_cast<u32>(data.size() / 2); }
    float at(u32 frame, u32 channel) const { return data[frame * 2 + channel]; }
    float l(u32 i) const { return at(i, 0); }
    float r(u32 i) const { return at(i, 1); }
};

inline double rms(const Stereo& s, u32 channel, u32 begin = 0, u32 end = ~0u) {
    end = std::min(end, s.frames());
    double sum = 0.0;
    for (u32 i = begin; i < end; ++i) sum += static_cast<double>(s.at(i, channel)) * s.at(i, channel);
    return std::sqrt(sum / (end - begin));
}

// Energy of the first difference (a crude high-frequency measure) of the left channel.
inline double hf_energy(const Stereo& s) {
    double sum = 0.0;
    for (u32 i = 1; i < s.frames(); ++i) sum += static_cast<double>(s.l(i) - s.l(i - 1)) * (s.l(i) - s.l(i - 1));
    return sum;
}

// Largest sample-to-sample jump on either channel.
inline double max_jump(const Stereo& s, u32 begin = 1) {
    float m = 0.0f;
    for (u32 i = begin; i < s.frames(); ++i) {
        for (const u32 c : {0u, 1u}) m = std::max(m, std::fabs(s.at(i, c) - s.at(i - 1, c)));
    }
    return m;
}

inline double max_abs(const Stereo& s, u32 begin = 0, u32 end = ~0u) {
    float m = 0.0f;
    for (u32 i = begin; i < std::min(end, s.frames()); ++i) {
        m = std::max({m, std::fabs(s.l(i)), std::fabs(s.r(i))});
    }
    return m;
}

// Frequency of a channel, from its positive-going zero crossings.
inline double frequency(const Stereo& s, u32 channel, u32 begin, u32 end) {
    int n = 0;
    for (u32 i = begin + 1; i < end; ++i) n += s.at(i - 1, channel) < 0.0f && s.at(i, channel) >= 0.0f ? 1 : 0;
    return static_cast<double>(n) * kRate / (end - begin);
}

inline double sine_rms(double amp) { return amp / std::sqrt(2.0); }

inline grim::PlayParams looping_2d(grim::SoundClass cls = grim::SoundClass::World, int priority = -1) {
    grim::PlayParams p;
    p.loop = true;
    p.sound_class = cls;
    p.priority = priority;
    return p;
}

inline grim::AudioConfig offline_config(u32 voices = 16) {
    grim::AudioConfig config;
    config.null_device = true;
    config.voices = voices;
    return config;
}

// A content directory of generated sounds, fs mounted on it and audio on the offline null device, all volumes at 1.
struct AudioFixture {
    std::filesystem::path dir;
    grim::AudioListener listener;
    grim::SoundId tone;   // 200 Hz, amplitude 0.5, 100 ms, loops seamlessly
    grim::SoundId hi;     // 1 kHz, amplitude 0.9, 100 ms, loops seamlessly
    grim::SoundId white;  // noise, amplitude 0.5, 1 s
    grim::SoundId dc;     // constant 0.5, 100 ms

    explicit AudioFixture(const grim::AudioConfig& config = offline_config()) {
        static int counter = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = std::filesystem::temp_directory_path() /
              ("grim_audio_" + std::to_string(stamp) + "_" + std::to_string(counter++));
        add_wav("sounds/tone.wav", sine(4800, 200.0, kRate, 0.5));
        add_wav("sounds/hi.wav", sine(4800, 1000.0, kRate, 0.9));
        add_wav("sounds/noise.wav", noise(48000, 0.5));
        add_wav("sounds/dc.wav", std::vector<i16>(4800, 16384));
        add_wav("music/track.wav", sine(4800, 480.0, kRate, 0.5));
        const std::string base = dir.string();
        grim::FsConfig fs_config;
        fs_config.base_dir = base.c_str();
        REQUIRE(grim::fs_init(fs_config).ok());
        for (grim::Cvar* c : {&grim::snd_volume, &grim::snd_sfxvolume, &grim::snd_musicvolume}) c->set("1");
        REQUIRE(grim::audio_init(config).ok());
        tone = load("sounds/tone.wav");
        hi = load("sounds/hi.wav");
        white = load("sounds/noise.wav");
        dc = load("sounds/dc.wav");
        update();
    }
    ~AudioFixture() {
        grim::audio_shutdown();
        grim::fs_shutdown();
        for (grim::Cvar* c : {&grim::snd_volume, &grim::snd_sfxvolume, &grim::snd_musicvolume}) c->reset();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    AudioFixture(const AudioFixture&) = delete;
    AudioFixture& operator=(const AudioFixture&) = delete;

    // Files can be added at any time (fs reads loose files).
    void add_text(const std::string& rel, const std::string& bytes) const {
        const std::filesystem::path path = dir / rel;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << bytes;
    }
    void add_wav(const std::string& rel, const std::vector<i16>& samples, u32 channels = 1, u32 rate = kRate) const {
        const std::vector<u8> wav = make_wav(samples, channels, rate);
        add_text(rel, std::string(wav.begin(), wav.end()));
    }
    grim::SoundId load(const std::string& rel) const {
        const grim::Result<grim::SoundId> r = grim::sound_try_load(rel);
        REQUIRE_MESSAGE(r.ok(), (r.ok() ? "" : r.error().message));
        return r.value();
    }

    void update() const { grim::audio_update(listener); }
    Stereo mix(u32 frames) const {
        Stereo s;
        s.data.assign(static_cast<size_t>(frames) * 2, 0.0f);
        REQUIRE(grim::audio_mix_offline(s.data.data(), frames));
        return s;
    }
    // The output once ramps, fades and volume changes have settled.
    Stereo settled(u32 frames = 4800) const {
        update();
        mix(4800);
        return mix(frames);
    }
    // The settled output of one sound playing alone.
    Stereo render(grim::SoundId id, const grim::PlayParams& params, u32 frames = 4800) const {
        const grim::VoiceHandle h = grim::sound_play(id, params);
        REQUIRE(h.valid());
        const Stereo out = settled(frames);
        grim::sound_stop(h);
        mix(2048);
        return out;
    }
};

}  // namespace audio_test
