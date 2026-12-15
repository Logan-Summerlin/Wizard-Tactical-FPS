// engine/audio mixer micro-benchmarks: one 1024-frame callback of the mixer
// (engine/audio/audio_internal.h Mixer, driven directly like the mixer unit
// tests: no device, no thread). 1024 frames at 48 kHz is 21.3 ms of audio,
// the device period on most desktop backends.
//
// Voices: looping 16-bit PCM (seeded noise, 1 s mono / stereo), 3/4 of
// them positional at 64..1500 units around a moving listener with occlusion
// and pitch 0.8..1.25 (resampling path), the rest 2D (UI / own weapon).
#include <cmath>
#include <vector>

#include "bench.h"
#include "engine/audio/audio_internal.h"
#include "engine/core/rng.h"

using namespace grim;
using namespace grim::audio_detail;

namespace {

constexpr u32 kFrames = 1024;
constexpr u32 kRate = 48000;

struct MixerFixture {
    Mixer mixer;
    StreamRing rings[kStreamCount];
    std::vector<f32> ring_samples;
    std::vector<i16> mono, stereo;
    std::vector<f32> out;
};

MixerFixture* make_fixture(u32 voices) {
    auto* f = new MixerFixture();
    f->ring_samples.assign(static_cast<usize>(kAudioStreamRingFrames) * 2u * kStreamCount, 0.0f);
    for (u32 s = 0; s < kStreamCount; ++s) {
        f->rings[s].samples = f->ring_samples.data() + static_cast<usize>(s) * kAudioStreamRingFrames * 2u;
    }
    Rng rng(0xA0D10u + voices);
    f->mono.resize(kRate);
    f->stereo.resize(kRate * 2u);
    for (i16& v : f->mono) v = static_cast<i16>(rng.range_i32(-12000, 12000));
    for (i16& v : f->stereo) v = static_cast<i16>(rng.range_i32(-12000, 12000));
    f->out.assign(kFrames * 2u, 0.0f);

    f->mixer.init(kRate, voices, f->rings);
    Command listener;
    listener.type = Cmd::Listener;
    listener.position = Vec3(0, 0, 64);
    listener.forward = Vec3(1, 0, 0);
    listener.right = Vec3(0, -1, 0);
    listener.up = Vec3(0, 0, 1);
    f->mixer.post(listener);
    for (u32 slot = 0; slot < voices; ++slot) {
        Command c;
        c.type = Cmd::Play;
        c.slot = static_cast<u8>(slot);
        c.generation = slot + 1;
        const bool positional = (slot % 4u) != 3u;
        const bool stereo = !positional && (slot % 8u) == 7u;
        c.channels = stereo ? 2 : 1;
        c.pcm = stereo ? f->stereo.data() : f->mono.data();
        c.frames = kRate;
        c.flags = kCmdLoop | (positional ? kCmdPositional : 0u);
        c.sound_class = static_cast<u8>(positional ? SoundClass::Spell : SoundClass::Ui);
        c.volume = rng.range_f32(0.3f, 1.0f);
        c.pitch = rng.range_f32(0.8f, 1.25f);
        c.radius = 1500.0f;
        c.occlusion = positional ? rng.range_f32(0.0f, 1.0f) : 0.0f;
        const f32 ang = rng.range_f32(0.0f, 6.2831853f);
        const f32 dist = rng.range_f32(64.0f, 1500.0f);
        c.position = Vec3(std::cos(ang) * dist, std::sin(ang) * dist, rng.range_f32(0.0f, 128.0f));
        f->mixer.post(c);
    }
    f->mixer.process_commands();
    return f;
}

void bench_mix(grim_bench::State& state, u32 voices) {
    // Fixtures live for the whole process (the mixer is ~100 KB).
    static MixerFixture* fixtures[65] = {};
    if (!fixtures[voices]) fixtures[voices] = make_fixture(voices);
    MixerFixture& f = *fixtures[voices];
    u32 block = 0;
    for (auto _ : state) {
        // The listener turns a little every callback (spatial targets move).
        Command l;
        l.type = Cmd::Listener;
        const f32 a = static_cast<f32>(block & 1023u) * 0.006f;
        l.position = Vec3(0, 0, 64);
        l.forward = Vec3(std::cos(a), std::sin(a), 0);
        l.right = Vec3(std::sin(a), -std::cos(a), 0);
        l.up = Vec3(0, 0, 1);
        f.mixer.post(l);
        f.mixer.render(f.out.data(), kFrames);
        ++block;
        grim_bench::do_not_optimize(f.out[0]);
        grim_bench::clobber_memory();
    }
    if (f.mixer.stats().voices.load() != voices) state.error("not every voice is playing");
    state.set_items_per_op(static_cast<double>(voices));
}

}  // namespace

GRIM_BENCHMARK(bm_mix_8, "audio/mix_1024_frames_8_voices",
               "one 1024-frame mixer callback (21.3 ms at 48 kHz) with 8 looping voices: quiet moment") {
    bench_mix(state, 8);
}

GRIM_BENCHMARK(bm_mix_32, "audio/mix_1024_frames_32_voices",
               "one 1024-frame mixer callback with 32 looping voices: a 5v5 fight (budget: kAudioMaxVoices 64)") {
    bench_mix(state, 32);
}
