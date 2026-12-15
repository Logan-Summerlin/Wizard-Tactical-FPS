// engine/audio: loading through the VFS, resampling to the device rate,
// sounds.gdf definitions (generated and the shipped content), Ogg Vorbis,
// and hostile input.
#include <doctest.h>

#include <cstring>

#include "audio_test_util.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"

using namespace audio_test;

TEST_CASE("audio: WAV loads through the VFS at the device rate without loss") {
    AudioFixture fx("load48");
    const std::vector<grim::i16> pcm = noise(4800, 0.8);
    fx.add_wav("sounds/test/noise48.wav", pcm, 1, kRate);
    fx.start();

    // Mixed-case virtual paths resolve to the same cached sound.
    const grim::SoundId id = fx.load("sounds/test/noise48.wav");
    CHECK(grim::sound_load("Sounds\\Test\\NOISE48.wav") == id);
    CHECK(grim::sound_count() == 1);

    const grim::SoundInfo* info = grim::sound_info(id);
    REQUIRE(info != nullptr);
    CHECK(info->frames == 4800);
    CHECK(info->channels == 1);
    CHECK(info->source_rate == kRate);
    CHECK(info->source_channels == 1);
    CHECK(info->bytes == 4800 * 2);
    CHECK(std::strcmp(info->path.c_str(), "sounds/test/noise48.wav") == 0);
    CHECK(grim::mem_stats(grim::MemTag::AudioSfx).current >= static_cast<grim::i64>(info->bytes));

    // 16-bit sources at 48 kHz round-trip bit-exactly: play 2D and compare.
    const grim::VoiceHandle h = grim::sound_play(id);
    REQUIRE(h.valid());
    const Stereo out = fx.mix(4800);
    for (grim::u32 i = 64; i < 4800; ++i) {
        const float expected = (static_cast<float>(pcm[i]) * (1.0f / 32768.0f)) * grim::kCenterGain;
        REQUIRE(out.l(i) == doctest::Approx(expected).epsilon(1e-6));
    }

    // Missing files and bad paths are errors, not crashes.
    CHECK_FALSE(grim::sound_try_load("sounds/missing.wav").ok());
    CHECK(grim::sound_try_load("sounds/missing.wav").code() == grim::ErrorCode::NotFound);
    CHECK(grim::sound_try_load("../escape.wav").code() == grim::ErrorCode::InvalidArgument);
    CHECK_FALSE(grim::sound_load("sounds/missing.wav").valid());
}

TEST_CASE("audio: 44.1 and 22.05 kHz sounds are resampled to 48 kHz") {
    AudioFixture fx("resample");
    fx.add_wav("sounds/s44.wav", sine(44100, 1000.0, 44100, 0.5), 1, 44100);  // 1 s at 1 kHz
    fx.add_wav("sounds/s22.wav", sine(22050, 500.0, 22050, 0.5), 1, 22050);   // 1 s at 500 Hz
    std::vector<grim::i16> st;
    const std::vector<grim::i16> left = sine(4410, 441.0, 44100, 0.4);
    const std::vector<grim::i16> right = sine(4410, 882.0, 44100, 0.2);
    for (size_t i = 0; i < left.size(); ++i) {
        st.push_back(left[i]);
        st.push_back(right[i]);
    }
    fx.add_wav("sounds/stereo44.wav", st, 2, 44100);
    fx.start();

    const grim::SoundId s44 = fx.load("sounds/s44.wav");
    const grim::SoundId s22 = fx.load("sounds/s22.wav");
    const grim::SoundId s2 = fx.load("sounds/stereo44.wav");
    const grim::SoundInfo* i44 = grim::sound_info(s44);
    const grim::SoundInfo* i22 = grim::sound_info(s22);
    const grim::SoundInfo* i2 = grim::sound_info(s2);
    REQUIRE((i44 && i22 && i2));
    CHECK(i44->source_rate == 44100);
    CHECK(i22->source_rate == 22050);
    // One second of source stays (about) one second at the device rate.
    CHECK(std::abs(static_cast<int>(i44->frames) - 48000) <= 4);
    CHECK(std::abs(static_cast<int>(i22->frames) - 48000) <= 4);
    CHECK(i2->channels == 2);
    CHECK(std::abs(static_cast<int>(i2->frames) - 4800) <= 4);

    // Pitch and level survive: 1 kHz -> 1000 cycles per second at 48 kHz.
    grim::sound_play(s44);
    Stereo out = fx.mix(48000);
    const int cycles = zero_crossings(out, 0, 1000, 47000);
    CHECK(cycles == doctest::Approx(1000.0 * 46000.0 / 48000.0).epsilon(0.01));
    const double expected_rms = 0.5 / std::sqrt(2.0) * grim::kCenterGain;
    CHECK(rms(out, 0, 1000, 47000) == doctest::Approx(expected_rms).epsilon(0.02));

    grim::sound_play(s22);
    out = fx.mix(48000);
    CHECK(zero_crossings(out, 0, 1000, 47000) == doctest::Approx(500.0 * 46000.0 / 48000.0).epsilon(0.01));
    CHECK(rms(out, 0, 1000, 47000) == doctest::Approx(expected_rms).epsilon(0.03));

    // Stereo 2D: channels stay separate (441 Hz left, 882 Hz right).
    grim::sound_play(s2);
    out = fx.mix(4800);
    CHECK(zero_crossings(out, 0, 200, 4600) == doctest::Approx(441.0 * 4400.0 / 48000.0).epsilon(0.1));
    CHECK(zero_crossings(out, 1, 200, 4600) == doctest::Approx(882.0 * 4400.0 / 48000.0).epsilon(0.1));
    CHECK(rms(out, 0, 200, 4600) == doctest::Approx(0.4 / std::sqrt(2.0)).epsilon(0.05));
    CHECK(rms(out, 1, 200, 4600) == doctest::Approx(0.2 / std::sqrt(2.0)).epsilon(0.05));
}

TEST_CASE("audio: Ogg Vorbis decodes as a sound effect") {
    AudioFixture fx("ogg");
    fx.start();
    std::ifstream f(grim_test::source_path("tests/client/audio/data/sine441_stereo.ogg"), std::ios::binary);
    REQUIRE(f.good());
    const std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    grim::Result<grim::SoundId> r = grim::sound_load_memory("sine441.ogg", bytes.data(), bytes.size());
    REQUIRE_MESSAGE(r.ok(), (r.ok() ? "" : r.error().message));
    const grim::SoundInfo* info = grim::sound_info(r.value());
    REQUIRE(info != nullptr);
    CHECK(info->source_rate == 44100);
    CHECK(info->channels == 2);
    CHECK(std::abs(static_cast<int>(info->frames) - 24000) <= 64);  // 0.5 s
    // Same name: cached.
    CHECK(grim::sound_load_memory("sine441.ogg", bytes.data(), bytes.size()).value() == r.value());

    grim::sound_play(r.value());
    const Stereo out = fx.mix(24000);
    CHECK(zero_crossings(out, 0, 2000, 22000) == doctest::Approx(441.0 * 20000.0 / 48000.0).epsilon(0.03));
    CHECK(rms(out, 0, 2000, 22000) == doctest::Approx(0.5 / std::sqrt(2.0)).epsilon(0.1));
}

TEST_CASE("audio: sound definitions parse, validate and precache") {
    AudioFixture fx("defs");
    fx.add_wav("sounds/a.wav", sine(480, 1000.0, kRate, 0.5));
    fx.add_wav("sounds/b.wav", sine(480, 500.0, kRate, 0.5));
    fx.add_text("sounds/test.gdf",
                "// test definitions\n"
                "sound \"Test/A\"   { file \"sounds/a.wav\"  volume 0.5  loop true  audible 1100  class footstep  "
                "priority 8 }\n"
                "sound \"test/b\" {\n"
                "    file \"sounds/b.wav\"\n"
                "    volume 9          // clamped to 4\n"
                "    audible 0         // 2D\n"
                "    class objective\n"
                "    priority 42       // clamped to 10\n"
                "    bogus 1           // warned, ignored\n"
                "}\n"
                "sound \"test/amb\"  { file \"sounds/b.wav\"  class ambient }\n"
                "sound \"test/badclass\"  { file \"sounds/b.wav\"  class wizardry }\n"
                "sound \"test/missing\" { file \"sounds/missing.wav\" }\n"
                "sound \"test/nofile\"  { volume 1 }\n"
                "something_else 1\n");
    fx.start();

    REQUIRE(grim::sound_defs_load("sounds/test.gdf").ok());
    CHECK(grim::sound_def_count() == 5);  // nofile is skipped

    const grim::SoundDefId a = grim::sound_def_find("TEST/a");  // case-insensitive
    REQUIRE(a.valid());
    const grim::SoundDef* da = grim::sound_def_get(a);
    CHECK(std::strcmp(da->name.c_str(), "test/a") == 0);
    CHECK(da->volume == doctest::Approx(0.5f));
    CHECK(da->loop);
    CHECK(da->audible == doctest::Approx(1100.0f));
    CHECK(da->sound_class == grim::SoundClass::Footstep);
    CHECK(da->priority == 8);
    CHECK(da->sound.valid());

    const grim::SoundDef* def_b = grim::sound_def_get(grim::sound_def_find("test/b"));
    REQUIRE(def_b != nullptr);
    CHECK(def_b->volume == doctest::Approx(4.0f));
    CHECK(def_b->audible == doctest::Approx(0.0f));
    CHECK(def_b->sound_class == grim::SoundClass::Objective);
    CHECK(def_b->priority == 10);
    CHECK_FALSE(def_b->loop);

    CHECK(grim::sound_def_get(grim::sound_def_find("test/amb"))->sound_class == grim::SoundClass::World);
    CHECK(grim::sound_def_get(grim::sound_def_find("test/badclass"))->sound_class == grim::SoundClass::World);
    CHECK(grim::sound_def_get(grim::sound_def_find("test/amb"))->audible ==
          doctest::Approx(grim::kDefaultAudibleRadius));
    const grim::SoundDefId missing = grim::sound_def_find("test/missing");
    REQUIRE(missing.valid());
    CHECK_FALSE(grim::sound_def_get(missing)->sound.valid());
    CHECK_FALSE(grim::sound_play(missing).valid());  // silent, warned once
    CHECK_FALSE(grim::sound_def_find("test/nofile").valid());
    CHECK_FALSE(grim::sound_def_find("").valid());

    // Both definitions share their file: one decoded sound each for a.wav, b.wav.
    CHECK(grim::sound_count() == 2);

    // A def with audible 0 plays 2D even when asked for a position.
    const grim::VoiceHandle h = grim::sound_play(grim::sound_def_find("test/b"), grim::PlayParams::at({5000, 0, 0}));
    REQUIRE(h.valid());
    fx.mix(256);
    CHECK(grim::sound_effective_gain(h) == doctest::Approx(4.0f));
    // sound_set_volume scales like PlayParams::volume: the definition volume stays.
    grim::sound_set_volume(h, 0.5f);
    fx.mix(64);
    CHECK(grim::sound_effective_gain(h) == doctest::Approx(2.0f));

    // Reloading replaces definitions by name.
    fx.add_text("sounds/override.gdf", "sound \"test/a\" { file \"sounds/b.wav\" volume 0.25 }\n");
    REQUIRE(grim::sound_defs_load("sounds/override.gdf").ok());
    CHECK(grim::sound_def_count() == 5);
    CHECK(grim::sound_def_get(grim::sound_def_find("test/a"))->volume == doctest::Approx(0.25f));

    // Unreadable / unparsable files fail cleanly.
    CHECK_FALSE(grim::sound_defs_load("sounds/none.gdf").ok());
    fx.add_text("sounds/broken.gdf", "sound \"x\" { file \"a.wav\" \n");
    CHECK_FALSE(grim::sound_defs_load("sounds/broken.gdf").ok());
}

TEST_CASE("audio: the shipped sounds.gdf loads and precaches every sound") {
    grim::FsConfig fs_config;
    const std::string base = grim_test::source_path("content");
    fs_config.base_dir = base.c_str();
    REQUIRE(grim::fs_init(fs_config).ok());
    grim::AudioConfig config;
    config.null_device = true;
    REQUIRE(grim::audio_init(config).ok());
    CHECK(grim::audio_config().voices == static_cast<grim::u32>(grim::snd_voices.i()));

    REQUIRE(grim::sound_defs_load("sounds/sounds.gdf").ok());
    CHECK(grim::sound_def_count() >= 28);
    grim::u32 loaded = 0;
    for (grim::u32 i = 1; i <= grim::sound_def_count(); ++i) {
        const grim::SoundDef* def = grim::sound_def_get(grim::SoundDefId{i});
        REQUIRE(def != nullptr);
        if (def->sound.valid()) ++loaded;
        CHECK(def->priority >= 0);
        CHECK(def->priority <= 10);
    }
    CHECK(loaded == grim::sound_def_count());

    const grim::SoundDef* step = grim::sound_def_get(grim::sound_def_find("player/footstep_stone1"));
    REQUIRE(step != nullptr);
    CHECK(step->sound_class == grim::SoundClass::Footstep);
    CHECK(step->audible == doctest::Approx(1100.0f));
    CHECK(step->priority == 8);
    const grim::SoundDef* cast = grim::sound_def_get(grim::sound_def_find("spells/fireball_explode"));
    REQUIRE(cast != nullptr);
    CHECK(cast->audible == doctest::Approx(3000.0f));
    CHECK(cast->sound_class == grim::SoundClass::Spell);
    const grim::SoundDef* torch = grim::sound_def_get(grim::sound_def_find("world/torch_loop"));
    REQUIRE(torch != nullptr);
    CHECK(torch->loop);
    // 22.05 kHz source resampled: 66150 frames -> 144000 at 48 kHz.
    const grim::SoundInfo* ti = grim::sound_info(torch->sound);
    REQUIRE(ti != nullptr);
    CHECK(ti->source_rate == 22050);
    CHECK(std::abs(static_cast<int>(ti->frames) - 144000) <= 8);
    const grim::SoundDef* click = grim::sound_def_get(grim::sound_def_find("ui/click"));
    REQUIRE(click != nullptr);
    CHECK(click->sound_class == grim::SoundClass::Ui);
    CHECK(click->audible == 0.0f);

    // Memory is attributed to audio.sfx and released at shutdown.
    const grim::i64 before = grim::mem_stats(grim::MemTag::AudioSfx).current;
    CHECK(before > 1000000);
    grim::audio_shutdown();
    CHECK(grim::mem_stats(grim::MemTag::AudioSfx).current < before / 100);
    grim::fs_shutdown();
}

TEST_CASE("audio: corrupt and hostile sound data never crashes") {
    AudioFixture fx("corrupt");
    fx.start();

    const std::vector<grim::u8> good = make_wav(sine(1000, 440.0, kRate, 0.5), 1, kRate);
    CHECK(grim::sound_load_memory("good", good.data(), good.size()).ok());

    // Empty and garbage buffers.
    CHECK_FALSE(grim::sound_load_memory("empty", good.data(), 0).ok());
    const char garbage[] = "this is definitely not an audio file, just text bytes........";
    CHECK_FALSE(grim::sound_load_memory("garbage", garbage, sizeof(garbage)).ok());

    // Every truncation of the header region.
    for (size_t n = 1; n < 64; ++n) {
        std::string name = "trunc" + std::to_string(n);
        grim::Result<grim::SoundId> r = grim::sound_load_memory(name, good.data(), n);
        if (r.ok()) CHECK(grim::sound_info(r.value())->frames > 0);
    }

    // Lying header fields: zero/huge channel counts, zero rate, giant data size.
    auto patched = [&](size_t offset, grim::u32 value, int bytes) {
        std::vector<grim::u8> b = good;
        for (int i = 0; i < bytes; ++i)
            b[offset + static_cast<size_t>(i)] = static_cast<grim::u8>((value >> (8 * i)) & 0xFF);
        return b;
    };
    const std::vector<std::vector<grim::u8>> lies = {
        patched(22, 0, 2), patched(22, 300, 2), patched(24, 0, 4),           patched(40, 0x7FFFFFF0u, 4),
        patched(34, 0, 2), patched(34, 13, 2),  patched(16, 0xFFFFFFF0u, 4), patched(4, 0, 4),
    };
    int index = 0;
    for (const std::vector<grim::u8>& b : lies) {
        grim::Result<grim::SoundId> r = grim::sound_load_memory("lie" + std::to_string(index++), b.data(), b.size());
        if (r.ok()) {
            const grim::SoundInfo* info = grim::sound_info(r.value());
            CHECK(info->frames > 0);
            CHECK(info->frames <= grim::kAudioMaxSoundFrames);
        }
    }

    // Random multi-byte corruption of a valid file.
    grim::Rng rng(0xA0D10u);
    for (int iter = 0; iter < 300; ++iter) {
        std::vector<grim::u8> b = good;
        const int flips = 1 + rng.range_i32(0, 7);
        for (int f = 0; f < flips; ++f) {
            const grim::u32 at = static_cast<grim::u32>(rng.range_i32(0, static_cast<grim::i32>(b.size()) - 1));
            b[at] = static_cast<grim::u8>(rng.next_u32());
        }
        const size_t len =
            (iter % 3 == 0) ? static_cast<size_t>(rng.range_i32(1, static_cast<grim::i32>(b.size()))) : b.size();
        grim::Result<grim::SoundId> r = grim::sound_load_memory("fuzz" + std::to_string(iter), b.data(), len);
        if (r.ok()) {
            const grim::VoiceHandle h = grim::sound_play(r.value());
            CHECK(h.valid());
        }
    }
    const Stereo out = fx.mix(4096);
    CHECK(max_abs(out) <= 1.0);
}
