// engine/audio: loading through the VFS, resampling to the device rate, sounds.gdf definitions (generated and the
// shipped content) and hostile input.
#include <doctest.h>

#include "audio_test_util.h"
#include "engine/core/memory.h"

using namespace audio_test;
using namespace grim;
using doctest::Approx;

namespace {

const SoundDef* def(const char* name) {
    const SoundDef* d = sound_def_get(sound_def_find(name));
    REQUIRE(d != nullptr);
    return d;
}

}  // namespace

TEST_CASE("audio: a WAV at the device rate loads through the VFS without loss, once") {
    const AudioFixture fx;
    const std::vector<i16> pcm = noise(4800, 0.8);
    fx.add_wav("sounds/test/noise48.wav", pcm);
    const u32 before = sound_count();
    const SoundId id = fx.load("sounds/test/noise48.wav");
    CHECK(sound_load("Sounds\\Test\\NOISE48.wav") == id);  // the same virtual path
    CHECK(sound_count() == before + 1);
    const SoundInfo* info = sound_info(id);
    REQUIRE(info != nullptr);
    CHECK((info->frames == 4800 && info->channels == 1 && info->source_rate == kRate && info->bytes == 9600));
    CHECK(info->path.view() == "sounds/test/noise48.wav");
    sound_play(id);
    const Stereo out = fx.mix(4800);
    for (u32 i = 64; i < 4800; ++i) REQUIRE(out.l(i) == Approx(pcm[i] * kSampleScale * kCenterGain).epsilon(1e-6));

    CHECK(sound_try_load("sounds/missing.wav").code() == ErrorCode::NotFound);
    CHECK(sound_try_load("../escape.wav").code() == ErrorCode::InvalidArgument);
    CHECK_FALSE(sound_load("sounds/missing.wav").valid());
}

TEST_CASE("audio: a changed file is read again; what cannot be read keeps the old sound") {
    const AudioFixture fx;
    fx.add_wav("sounds/test/edit.wav", noise(4800, 0.8));
    fx.add_text("sounds/edit.gdf", "sound edit { file \"sounds/test/edit.wav\" }");
    REQUIRE(sound_defs_load("sounds/edit.gdf").ok());
    CHECK(sound_info(def("edit")->sound)->frames == 4800);
    fx.add_wav("sounds/test/edit.wav", noise(2400, 0.8));
    REQUIRE(sound_reload("sounds/test/edit.wav").ok());
    CHECK(sound_info(def("edit")->sound)->frames == 2400);
    CHECK(sound_load("sounds/test/edit.wav") == def("edit")->sound);
    fx.add_text("sounds/test/edit.wav", "not a sound");
    CHECK_FALSE(sound_reload("sounds/test/edit.wav").ok());
    CHECK(sound_info(def("edit")->sound)->frames == 2400);
    CHECK(sound_load("sounds/test/edit.wav") == def("edit")->sound);
    CHECK(sound_reload("sounds/never_loaded.wav").ok());
}

TEST_CASE("audio: other sample rates and Ogg Vorbis are resampled to 48 kHz") {
    const AudioFixture fx;
    fx.add_wav("sounds/s44.wav", sine(44100, 1000.0, 44100, 0.5), 1, 44100);
    fx.add_wav("sounds/s22.wav", sine(22050, 500.0, 22050, 0.5), 1, 22050);
    std::vector<i16> stereo;
    for (u32 i = 0; i < 44100; ++i) {
        stereo.push_back(to_i16(0.4 * std::sin(kTau * 441.0 * i / 44100)));
        stereo.push_back(to_i16(0.2 * std::sin(kTau * 882.0 * i / 44100)));
    }
    fx.add_wav("sounds/stereo44.wav", stereo, 2, 44100);
    std::filesystem::copy_file(grim_test::source_path(kOggFile), fx.dir / "sounds/sine441.ogg");
    struct Case {
        const char* file;
        u32 rate, channels, frames;
        double freq[2], amp[2];
    };
    for (const Case& c : {Case{"sounds/s44.wav", 44100, 1, 48000, {1000, 1000}, {0.5, 0.5}},
                          Case{"sounds/s22.wav", 22050, 1, 48000, {500, 500}, {0.5, 0.5}},
                          Case{"sounds/stereo44.wav", 44100, 2, 48000, {441, 882}, {0.4, 0.2}},
                          Case{"sounds/sine441.ogg", 44100, 2, 24000, {441, 441}, {0.5, 0.5}}}) {
        CAPTURE(c.file);
        const SoundId id = fx.load(c.file);
        const SoundInfo* info = sound_info(id);
        REQUIRE(info != nullptr);
        CHECK((info->source_rate == c.rate && info->channels == c.channels));
        CHECK(std::abs(static_cast<int>(info->frames) - static_cast<int>(c.frames)) <= 64);
        sound_play(id);
        const Stereo out = fx.mix(c.frames);
        const double gain = c.channels == 1 ? kCenterGain : 1.0;  // stereo channels stay separate
        for (const u32 ch : {0u, 1u}) {
            CHECK(frequency(out, ch, 1000, c.frames - 1000) == Approx(c.freq[ch]).epsilon(0.01));
            CHECK(rms(out, ch, 1000, c.frames - 1000) == Approx(sine_rms(c.amp[ch]) * gain).epsilon(0.02));
        }
        fx.mix(1000);
    }
}

TEST_CASE("audio: sound definitions parse, validate and precache") {
    const AudioFixture fx;
    fx.add_wav("sounds/a.wav", sine(480, 1000.0, kRate, 0.5));
    fx.add_wav("sounds/b.wav", sine(480, 500.0, kRate, 0.5));
    fx.add_text("sounds/test.gdf", R"(
        sound "Test/A" { file "sounds/a.wav" volume 0.5 loop true audible 1100 class footstep priority 8 }
        sound "test/b" { file "sounds/b.wav" volume 9 audible 0 class objective priority 42 bogus 1 }
        sound "test/amb" { file "sounds/b.wav" class ambient }
        sound "test/badclass" { file "sounds/b.wav" class wizardry }
        sound "test/missing" { file "sounds/missing.wav" }
        sound "test/nofile" { volume 1 }
        something_else 1
    )");
    const u32 sounds = sound_count();
    REQUIRE(sound_defs_load("sounds/test.gdf").ok());
    CHECK(sound_def_count() == 5);       // nofile is skipped
    CHECK(sound_count() == sounds + 2);  // definitions share their file

    const SoundDef* a = def("TEST/a");  // case-insensitive
    CHECK(a->name.view() == "test/a");
    CHECK((a->volume == 0.5f && a->loop && a->audible == 1100.0f && a->sound_class == SoundClass::Footstep));
    CHECK((a->priority == 8 && a->sound.valid()));
    const SoundDef* b = def("test/b");
    CHECK((b->volume == 4.0f && !b->loop && b->audible == 0.0f && b->sound_class == SoundClass::Objective));
    CHECK(b->priority == 10);  // clamped, as the volume
    CHECK((def("test/amb")->sound_class == SoundClass::World && def("test/amb")->audible == kDefaultAudibleRadius));
    CHECK(def("test/badclass")->sound_class == SoundClass::World);
    CHECK_FALSE(def("test/missing")->sound.valid());
    CHECK_FALSE(sound_play(sound_def_find("test/missing")).valid());
    CHECK_FALSE(sound_def_find("test/nofile").valid());
    CHECK_FALSE(sound_def_find("").valid());

    // A definition with audible 0 plays 2D even when asked for a position; the volumes multiply.
    const VoiceHandle h = sound_play(sound_def_find("test/b"), PlayParams::at({5000, 0, 0}));
    fx.mix(256);
    CHECK(sound_effective_gain(h) == Approx(4.0f));
    sound_set_volume(h, 0.5f);
    fx.mix(64);
    CHECK(sound_effective_gain(h) == Approx(2.0f));

    // Reloading replaces definitions by name; unreadable or unparsable files fail cleanly.
    fx.add_text("sounds/override.gdf", "sound \"test/a\" { file \"sounds/b.wav\" volume 0.25 }\n");
    REQUIRE(sound_defs_load("sounds/override.gdf").ok());
    CHECK(sound_def_count() == 5);
    CHECK(def("test/a")->volume == 0.25f);
    CHECK_FALSE(sound_defs_load("sounds/none.gdf").ok());
    fx.add_text("sounds/broken.gdf", "sound \"x\" { file \"a.wav\" \n");
    CHECK_FALSE(sound_defs_load("sounds/broken.gdf").ok());
}

TEST_CASE("audio: the shipped sounds.gdf loads and precaches every sound") {
    FsConfig fs_config;
    const std::string base = grim_test::source_path("content");
    fs_config.base_dir = base.c_str();
    REQUIRE(fs_init(fs_config).ok());
    REQUIRE(audio_init(offline_config()).ok());
    REQUIRE(sound_defs_load("sounds/sounds.gdf").ok());
    CHECK(sound_def_count() >= 28);
    for (u32 i = 1; i <= sound_def_count(); ++i) {
        const SoundDef* d = sound_def_get(SoundDefId{i});
        REQUIRE(d != nullptr);
        CAPTURE(d->name.c_str());
        CHECK((d->sound.valid() && d->priority >= 0 && d->priority <= 10));
    }
    // The hearing radii that gameplay depends on.
    const SoundDef* step = def("player/footstep_stone1");
    CHECK((step->sound_class == SoundClass::Footstep && step->audible == 1100.0f && step->priority == 8));
    const SoundDef* blast = def("spells/fireball_explode");
    CHECK((blast->sound_class == SoundClass::Spell && blast->audible == 3000.0f));
    CHECK(def("world/torch_loop")->loop);
    CHECK((def("ui/click")->sound_class == SoundClass::Ui && def("ui/click")->audible == 0.0f));

    const i64 before = mem_stats(MemTag::AudioSfx).current;
    CHECK(before > 1000000);
    audio_shutdown();
    CHECK(mem_stats(MemTag::AudioSfx).current < before / 100);
    fs_shutdown();
}

TEST_CASE("audio: WAV headers that lie are rejected or bounded") {
    const AudioFixture fx;
    const std::vector<u8> good = make_wav(sine(1000, 440.0, kRate, 0.5), 1, kRate);
    CHECK(sound_load_memory("good", good.data(), good.size()).ok());
    CHECK_FALSE(sound_load_memory("empty", good.data(), 0).ok());
    CHECK_FALSE(sound_load_memory("garbage", "this is not an audio file, just text bytes", 42).ok());
    struct Lie {
        size_t offset;
        u32 value;
        int bytes;
    };
    for (const Lie& lie : {Lie{22, 0, 2}, Lie{22, 300, 2}, Lie{24, 0, 4}, Lie{40, 0x7FFFFFF0u, 4}, Lie{34, 0, 2},
                           Lie{34, 13, 2}, Lie{16, 0xFFFFFFF0u, 4}, Lie{4, 0, 4}}) {
        std::vector<u8> b = good;
        for (int i = 0; i < lie.bytes; ++i)
            b[lie.offset + static_cast<size_t>(i)] = static_cast<u8>(lie.value >> 8 * i);
        const std::string name = "lie" + std::to_string(lie.offset) + "_" + std::to_string(lie.value);
        const Result<SoundId> r = sound_load_memory(name, b.data(), b.size());
        if (!r.ok()) continue;
        const u32 frames = sound_info(r.value())->frames;
        CHECK((frames > 0 && frames <= kAudioMaxSoundFrames));
    }
}
