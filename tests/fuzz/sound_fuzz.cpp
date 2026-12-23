// Fuzz target: sound_load_memory (engine/audio/audio.h): miniaudio's WAV / FLAC / MP3 / Ogg decoders behind our format
// validation, frame limit and resampling. Input: a sound file.
#include "engine/audio/audio.h"
#include "tests/fuzz/fuzz_common.h"

using namespace grim_fuzz;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    init_logging();
    grim::AudioConfig cfg;
    cfg.null_device = true;
    cfg.voices = 8;
    check(static_cast<bool>(grim::audio_init(cfg)));
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const grim::Result<grim::SoundId> r = grim::sound_load_memory("fuzz", size ? data : nullptr, size);
    if (r) {
        const grim::SoundInfo* info = grim::sound_info(r.value());
        check(info != nullptr && (info->channels == 1 || info->channels == 2));
        check(info->frames >= 1 && info->frames <= grim::kAudioMaxSoundFrames);
        check(info->source_rate >= 1000 && info->source_rate <= 768000);
        check(info->bytes == static_cast<grim::u64>(info->frames) * info->channels * 2u);
        check(grim::sound_count() == 1);
    }
    grim::sound_unload_all();
    check(grim::sound_count() == 0);
    return 0;
}
