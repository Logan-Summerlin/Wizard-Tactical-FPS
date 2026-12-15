// Music and ambience streams (main thread side).
//
// Each stream owns the compressed file (MemTag::AudioStream Blob) and a
// miniaudio decoder reading it from memory. audio_update (and
// audio_mix_offline between chunks) decodes stereo f32 at the device rate
// into the stream's ring (kAudioStreamRingFrames frames); the mixer consumes
// it. Looping seeks the decoder to frame 0 and keeps writing, so the seam is
// continuous. The ring is never rewound while the mixer may read it:
// starting a new track records the current write position and the mixer
// jumps there after fading the old track out (Mixer::apply StreamStart).
#include "engine/audio/audio_internal.h"
#include "engine/audio/audio_ma.h"
#include "engine/core/log.h"
#include "engine/fs/fs.h"

namespace grim {
namespace audio_detail {

struct StreamProducer {
    bool active = false;  // decoding and (should be) playing
    bool loop = false;
    bool eof = false;  // decoder reached the end of a non-looping track
    bool start_pending = false;
    bool stop_pending = false;
    bool volume_pending = false;
    u32 generation = 0;
    f32 volume = 1.0f;
    f32 stop_fade = 0.25f;
    f32 start_fade = 0.0f;
    u64 start_pos = 0;
    u64 frames_since_seek = 0;
    ma_decoder* decoder = nullptr;  // mem_alloc(MemTag::AudioStream)
    Blob file;
    FixedString<128> path;
};

namespace {

constexpr u32 kRefillChunkFrames = 4096;
// Steady-state fill level: half the ring (~0.34 s at 48 kHz), which covers
// main-thread hitches and leaves the other half for a track switch.
constexpr u64 kStreamFillFrames = kAudioStreamRingFrames / 2;
constexpr f32 kStreamStartFadeSeconds = 0.005f;

void close_decoder(StreamProducer& p) {
    if (p.decoder) {
        ma_decoder_uninit(p.decoder);
        mem_free(p.decoder);
        p.decoder = nullptr;
    }
    p.file.reset();
}

void post_start(u32 index) {
    StreamProducer& p = *state().producers[index];
    Command c;
    c.type = Cmd::StreamStart;
    c.slot = static_cast<u8>(index);
    c.generation = p.generation;
    c.stream_pos = p.start_pos;
    c.volume = p.volume;
    c.fade = p.start_fade;
    p.start_pending = !post_command(c);
    if (!p.start_pending) p.volume_pending = false;  // the start carried the volume
}

void post_stop(u32 index) {
    StreamProducer& p = *state().producers[index];
    Command c;
    c.type = Cmd::StreamStop;
    c.slot = static_cast<u8>(index);
    c.fade = p.stop_fade;
    p.stop_pending = !post_command(c);
}

void post_volume(u32 index) {
    StreamProducer& p = *state().producers[index];
    Command c;
    c.type = Cmd::StreamVolume;
    c.slot = static_cast<u8>(index);
    c.volume = p.volume;
    p.volume_pending = !post_command(c);
}

void refill(u32 index) {
    AudioState& s = state();
    StreamProducer& p = *s.producers[index];
    if (!p.active || p.eof || !p.decoder) return;
    StreamRing& ring = s.rings[index];
    u64 w = ring.write_pos.load(std::memory_order_relaxed);
    const u64 r = ring.read_pos.load(std::memory_order_acquire);
    const u64 used = w >= r ? w - r : kAudioStreamRingFrames;
    u64 space = used < kAudioStreamRingFrames ? kAudioStreamRingFrames - used : 0;
    // Keep only kStreamFillFrames of THIS track buffered. While an old track
    // is still being faded out of the ring (r < start_pos) the free half is
    // where the new track goes, so the switch never starves the mixer.
    const u64 current_begin = r > p.start_pos ? r : p.start_pos;
    const u64 buffered = w > current_begin ? w - current_begin : 0;
    const u64 wanted = buffered < kStreamFillFrames ? kStreamFillFrames - buffered : 0;
    if (space > wanted) space = wanted;
    bool ended = false;
    while (space > 0) {
        const u32 offset = static_cast<u32>(w & (kAudioStreamRingFrames - 1));
        u64 want = kAudioStreamRingFrames - offset;  // contiguous room
        if (want > space) want = space;
        if (want > kRefillChunkFrames) want = kRefillChunkFrames;
        ma_uint64 got = 0;
        const ma_result res =
            ma_decoder_read_pcm_frames(p.decoder, ring.samples + static_cast<usize>(offset) * 2u, want, &got);
        if (got > want) got = 0;  // defensive
        w += got;
        space -= got;
        p.frames_since_seek += got;
        if (got == want && res == MA_SUCCESS) continue;
        // End of the file (or a decode error, treated as the end).
        if (p.loop && p.frames_since_seek > 0 && ma_decoder_seek_to_pcm_frame(p.decoder, 0) == MA_SUCCESS) {
            p.frames_since_seek = 0;
            continue;
        }
        ended = true;
        break;
    }
    ring.write_pos.store(w, std::memory_order_release);
    if (ended) {
        p.eof = true;
        ring.end_pos.store(w, std::memory_order_release);
    }
}

Status stream_play(u32 index, std::string_view path, bool loop) {
    AudioState& s = state();
    if (!s.initialized || !s.producers[index]) return make_error(ErrorCode::Internal, "audio is not initialised");
    StreamProducer& p = *s.producers[index];

    Result<Blob> file = fs_read(path, MemTag::AudioStream);
    if (!file) return error_with_context(file.error(), "stream");
    ma_decoder* decoder =
        static_cast<ma_decoder*>(mem_alloc(sizeof(ma_decoder), alignof(ma_decoder), MemTag::AudioStream));
    if (!decoder) return make_error(ErrorCode::OutOfMemory, "stream decoder");
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, s.config.sample_rate);
    cfg.allocationCallbacks = ma_callbacks(MemTag::AudioStream);
    const ma_result res = ma_decoder_init_memory(file->data(), file->size(), &cfg, decoder);
    if (res != MA_SUCCESS) {
        mem_free(decoder);
        return make_error(res == MA_NO_BACKEND ? ErrorCode::Unsupported : ErrorCode::Corrupt,
                          "stream %.*s: cannot decode (%s)", static_cast<int>(path.size() > 120 ? 120 : path.size()),
                          path.data(), ma_result_description(res));
    }

    close_decoder(p);
    p.decoder = decoder;
    p.file = std::move(file.value());
    p.path.assign(path);
    p.loop = loop;
    p.eof = false;
    p.active = true;
    p.frames_since_seek = 0;
    p.generation = (p.generation + 1) & 0x7fffffffu;
    if (p.generation == 0) p.generation = 1;
    p.stop_pending = false;
    p.start_fade = kStreamStartFadeSeconds;

    StreamRing& ring = s.rings[index];
    ring.end_pos.store(~0ull, std::memory_order_release);
    p.start_pos = ring.write_pos.load(std::memory_order_relaxed);
    post_start(index);
    refill(index);
    return {};
}

void stream_stop(u32 index, f32 fade_seconds) {
    AudioState& s = state();
    if (!s.initialized || !s.producers[index]) return;
    StreamProducer& p = *s.producers[index];
    if (!p.active && !p.start_pending) return;
    close_decoder(p);
    p.active = false;
    p.start_pending = false;
    p.volume_pending = false;
    p.stop_fade =
        fade_seconds == fade_seconds && fade_seconds > 0.0f ? (fade_seconds < 30.0f ? fade_seconds : 30.0f) : 0.0f;
    post_stop(index);
}

void stream_set_volume(u32 index, f32 volume) {
    AudioState& s = state();
    if (!s.initialized || !s.producers[index]) return;
    StreamProducer& p = *s.producers[index];
    p.volume = volume == volume ? (volume < 0.0f ? 0.0f : (volume > 4.0f ? 4.0f : volume)) : 1.0f;
    if (p.start_pending) return;  // the pending start carries the volume
    post_volume(index);
}

bool stream_is_playing(u32 index) {
    AudioState& s = state();
    if (!s.initialized || !s.producers[index]) return false;
    const StreamProducer& p = *s.producers[index];
    if (!p.active) return false;
    if (!p.eof) return true;
    const StreamRing& ring = s.rings[index];
    return ring.read_pos.load(std::memory_order_acquire) < ring.end_pos.load(std::memory_order_acquire);
}

}  // namespace

void streams_init() {
    AudioState& s = state();
    for (u32 i = 0; i < kStreamCount; ++i) {
        if (!s.producers[i]) s.producers[i] = mem_new<StreamProducer>(MemTag::AudioStream);
    }
}

void streams_shutdown() {
    AudioState& s = state();
    for (u32 i = 0; i < kStreamCount; ++i) {
        if (!s.producers[i]) continue;
        close_decoder(*s.producers[i]);
        mem_delete(s.producers[i]);
        s.producers[i] = nullptr;
    }
}

void streams_refill() {
    for (u32 i = 0; i < kStreamCount; ++i) {
        if (state().producers[i]) refill(i);
    }
}

void streams_flush_pending() {
    AudioState& s = state();
    for (u32 i = 0; i < kStreamCount; ++i) {
        StreamProducer* p = s.producers[i];
        if (!p) continue;
        if (p->stop_pending) post_stop(i);
        if (p->start_pending) post_start(i);
        if (p->volume_pending && !p->start_pending) post_volume(i);
    }
}

void streams_restart() {
    AudioState& s = state();
    for (u32 i = 0; i < kStreamCount; ++i) {
        StreamProducer* p = s.producers[i];
        if (!p) continue;
        p->stop_pending = false;
        if (!p->active || p->eof) {
            // A finished or stopped stream does not survive a restart.
            close_decoder(*p);
            p->active = false;
            p->start_pending = false;
            continue;
        }
        p->start_pos = s.rings[i].write_pos.load(std::memory_order_relaxed);
        p->start_fade = kStreamStartFadeSeconds;
        post_start(i);
        refill(i);
    }
}

}  // namespace audio_detail

using namespace audio_detail;

Status music_play(std::string_view path, bool loop) { return stream_play(kStreamMusic, path, loop); }
void music_stop(f32 fade_seconds) { stream_stop(kStreamMusic, fade_seconds); }
void music_set_volume(f32 volume) { stream_set_volume(kStreamMusic, volume); }
bool music_is_playing() { return stream_is_playing(kStreamMusic); }

Status ambience_play(std::string_view path, bool loop) { return stream_play(kStreamAmbience, path, loop); }
void ambience_stop(f32 fade_seconds) { stream_stop(kStreamAmbience, fade_seconds); }
void ambience_set_volume(f32 volume) { stream_set_volume(kStreamAmbience, volume); }
bool ambience_is_playing() { return stream_is_playing(kStreamAmbience); }

}  // namespace grim
