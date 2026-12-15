// Fuzz target: sound file loading (engine/audio: sound_load_memory, the same
// decode path as sound_load for files: miniaudio probing WAV / FLAC / MP3 /
// Ogg Vorbis, our format validation (channels 1..32, 1000..768000 Hz), the
// frame limit (kAudioMaxSoundFrames), resampling to the device rate,
// conversion to s16 and registration in the sound cache).
//
// Audio runs on the offline null device (no output device, no mixer thread
// timing). Every input's sound is unloaded again (sound_unload_all), so the
// cache never carries state to the next input. The decoders themselves are
// third-party (miniaudio / dr_libs / stb_vorbis inside miniaudio.h); a crash
// inside them is reported as a third-party finding.
#include <cstdint>
#include <cstdlib>

#include "engine/audio/audio.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

void check(bool ok) {
    if (!ok) std::abort();
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    grim::AudioConfig cfg;
    cfg.null_device = true;
    cfg.voices = 8;
    if (!grim::audio_init(cfg)) std::abort();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    grim::Result<grim::SoundId> r = grim::sound_load_memory("fuzz", size ? data : nullptr, size);
    if (r) {
        const grim::SoundInfo* info = grim::sound_info(r.value());
        check(info != nullptr);
        check(info->channels == 1 || info->channels == 2);
        check(info->frames >= 1 && info->frames <= grim::kAudioMaxSoundFrames);
        check(info->source_rate >= 1000 && info->source_rate <= 768000);
        check(info->bytes == static_cast<grim::u64>(info->frames) * info->channels * 2u);
        check(grim::sound_count() == 1);
    }
    grim::sound_unload_all();
    check(grim::sound_count() == 0);
    return 0;
}
