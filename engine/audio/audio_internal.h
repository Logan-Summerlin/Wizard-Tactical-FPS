// engine/audio internals shared by its translation units. Not part of the
// public API (tests may include it to exercise the mixer directly).
//
//   audio_mixer.cpp   Mixer: runs on the audio thread (device callback) or,
//                     for null devices, synchronously on the main thread.
//   audio_sound.cpp   decoding (miniaudio), the sound cache, sounds.gdf.
//   audio_stream.cpp  music/ambience producers (main thread).
//   audio.cpp         init/shutdown/update, device, voice allocation and the
//                     playback API, console commands and cvars.
#pragma once

#include <atomic>

#include "engine/audio/audio.h"
#include "engine/audio/spsc_queue.h"
#include "engine/core/array.h"
#include "engine/core/hash_map.h"
#include "engine/core/memory.h"
#include "engine/fs/blob.h"

namespace grim::audio_detail {

inline constexpr u32 kMixBlockFrames = 64;   // spatial targets and ramps are evaluated per block
inline constexpr u32 kMaxTails = 16;         // fade-out tails of stopped/stolen voices
inline constexpr u32 kStreamCount = 2;       // music + ambience
inline constexpr u32 kStreamMusic = 0;
inline constexpr u32 kStreamAmbience = 1;
inline constexpr f32 kStartFadeSeconds = 64.0f / 48000.0f;  // one block at 48 kHz (~1.3 ms)
inline constexpr f32 kStopFadeSeconds = 0.010f;             // stop / steal fade-out
inline constexpr f32 kOcclusionSmoothSeconds = 0.100f;      // full occlusion swing takes 100 ms
inline constexpr f32 kRearSmoothSeconds = 0.050f;           // full front/back swing takes 50 ms
inline constexpr f32 kBusSmoothSeconds = 0.020f;            // bus volume ramps
inline constexpr f32 kStreamSwitchFadeSeconds = 0.010f;     // crossfade when a stream is replaced
inline constexpr f32 kLimiterThreshold = 0.891f;            // -1 dBFS
inline constexpr f32 kLimiterAttackSeconds = 0.001f;
inline constexpr f32 kLimiterReleaseSeconds = 0.200f;
inline constexpr f32 kInaudibleGain = 1e-5f;                // below this a voice is "virtual"

// ---------------------------------------------------------------------------
// Commands (main thread -> mixer)
// ---------------------------------------------------------------------------

enum class Cmd : u8 {
    None,
    Play,          // slot, generation, sound data, params
    Stop,          // slot, generation (fade out)
    Params,        // slot, generation, position/volume/pitch/occlusion (flags select)
    Listener,      // listener frame
    Globals,       // bus volumes
    StopAll,       // flags: kCmdImmediate cuts without fade (sync before unloading)
    StreamStart,   // slot = stream, start_pos, volume, fade
    StreamStop,    // slot = stream, fade
    StreamVolume,  // slot = stream, volume
    Fence,         // generation = fence id; acknowledged through Mixer::fence_ack()
};

enum CmdFlags : u32 {
    kCmdLoop = 1u << 0,
    kCmdPositional = 1u << 1,
    kCmdImmediate = 1u << 2,
    kCmdSetPosition = 1u << 3,
    kCmdSetVolume = 1u << 4,
    kCmdSetPitch = 1u << 5,
    kCmdSetOcclusion = 1u << 6,
};

struct Command {
    Cmd type = Cmd::None;
    u8 slot = 0;          // voice slot or stream index
    u8 channels = 0;      // Play: 1 or 2
    u8 sound_class = 0;   // Play: SoundClass
    u32 generation = 0;   // voice generation (24 bits), stream generation or fence id
    u32 flags = 0;        // CmdFlags
    u32 frames = 0;       // Play: frames of pcm
    const i16* pcm = nullptr;
    u64 stream_pos = 0;   // StreamStart: ring position where the new track begins
    f32 volume = 1.0f;    // Play/Params/StreamStart/StreamVolume; Globals: master
    f32 pitch = 1.0f;     // Play/Params; Globals: sfx bus
    f32 radius = 0.0f;    // Play; Globals: music bus
    f32 occlusion = 0.0f; // Play/Params (target)
    f32 fade = 0.0f;      // StreamStart/StreamStop: seconds
    Vec3 position;        // Play/Params; Listener: position
    Vec3 forward;         // Listener
    Vec3 right;           // Listener
    Vec3 up;              // Listener
};

// ---------------------------------------------------------------------------
// Stream ring (main thread produces decoded stereo f32, mixer consumes)
// ---------------------------------------------------------------------------

struct StreamRing {
    f32* samples = nullptr;  // kAudioStreamRingFrames * 2 floats
    // Free-running frame positions. write_pos: producer-owned (release on
    // publish); read_pos: consumer-owned (release after consuming).
    alignas(64) std::atomic<u64> write_pos{0};
    alignas(64) std::atomic<u64> read_pos{0};
    // Producer sets the position where a non-looping track ends (~0 = open).
    std::atomic<u64> end_pos{~0ull};
};

// ---------------------------------------------------------------------------
// Mixer (audio thread)
// ---------------------------------------------------------------------------

enum class VoiceState : u8 { Free, Playing, Stopping };

struct MixVoice {
    // Source
    const i16* pcm = nullptr;
    u32 frames = 0;
    u8 channels = 1;
    bool loop = false;
    bool positional = false;
    SoundClass sound_class = SoundClass::World;
    VoiceState state = VoiceState::Free;
    u32 generation = 0;
    u64 cursor = 0;  // 32.32 fixed-point frame position
    u64 step = 0;    // 32.32 increment per output frame (pitch)
    // Parameters
    Vec3 position;
    f32 radius = 0.0f;
    f32 volume = 1.0f;
    f32 occlusion_target = 0.0f;
    // Smoothed state
    f32 occlusion = 0.0f;
    f32 rear = 0.0f;
    f32 env = 0.0f;       // start/stop envelope 0..1
    f32 env_rate = 0.0f;  // envelope change per frame
    f32 gain_l = 0.0f;    // total channel gains applied at the end of the last block
    f32 gain_r = 0.0f;
    f32 lp_rear = 0.0f;   // filter states (positional voices)
    f32 lp_occ1 = 0.0f;
    f32 lp_occ2 = 0.0f;
    f32 effective = 0.0f; // env * volume * distance * occlusion of the last block
};

enum class StreamState : u8 { Idle, Playing, Stopping, Switching };

struct MixStream {
    StreamState state = StreamState::Idle;
    u32 generation = 0;
    u64 pending_start = 0;  // Switching: ring position of the next track
    f32 pending_fade = 0.0f;
    f32 volume = 1.0f;
    f32 env = 0.0f;
    f32 env_rate = 0.0f;
    f32 gain = 0.0f;  // applied at the end of the last block
};

class Mixer {
public:
    Mixer() = default;
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;
    ~Mixer() = default;

    void init(u32 sample_rate, u32 voice_count, StreamRing* rings);

    // Audio thread (or the main thread for null devices): applies queued
    // commands, then renders `frames` interleaved stereo frames into `out`.
    void render(f32* out, u32 frames);
    // Null realtime devices: applies commands and advances voices and streams
    // by `frames` without mixing (voices finish on time, nothing is output).
    void advance_silent(u32 frames);
    // Applies queued commands only (null devices: synchronous sync points).
    void process_commands();

    // Main thread.
    bool post(const Command& cmd) { return queue_.push(cmd); }
    u32 queue_size() const { return queue_.size_approx(); }
    void reset_queue() { queue_.reset(); }

    // Published state (any thread).
    u32 finished_generation(u32 slot) const { return finished_gen_[slot].load(std::memory_order_acquire); }
    f32 voice_gain(u32 slot) const { return published_gain_[slot].load(std::memory_order_relaxed); }
    u32 fence_ack() const { return fence_ack_.load(std::memory_order_acquire); }
    u32 voice_count() const { return voice_count_; }
    u32 sample_rate() const { return sample_rate_; }

    struct Stats {
        std::atomic<u64> callbacks{0};
        std::atomic<u64> tail_overflows{0};
        std::atomic<u64> stream_underruns{0};
        std::atomic<u64> mix_ns_total{0};
        std::atomic<u64> mix_ns_last{0};
        std::atomic<u64> mix_ns_max{0};
        std::atomic<u32> last_frames{0};
        std::atomic<u32> voices{0};
        std::atomic<u32> voices_audible{0};
    };
    const Stats& stats() const { return stats_; }
    // Published per stream: generation of the last stream that went idle.
    u32 stream_idle_generation(u32 stream) const {
        return stream_idle_gen_[stream].load(std::memory_order_acquire);
    }

private:
    void apply(const Command& cmd);
    void start_voice(const Command& cmd);
    void move_to_tail(MixVoice& v);
    void release_voice(MixVoice& v, i32 slot);
    // Mixes one block of one voice into acc (interleaved stereo). Returns
    // false when the voice finished during this block.
    bool mix_voice(MixVoice& v, f32* acc, u32 n, bool* audible);
    u32 fetch(MixVoice& v, f32* dst, u32 n);
    void mix_stream(u32 index, f32* acc, u32 n);
    void advance_voice_silent(MixVoice& v, u32 n, i32 slot);
    void advance_stream_silent(u32 index, u32 n);
    void stream_finish_stop(u32 index);

    SpscQueue<Command, kAudioCommandQueueCapacity> queue_;

    u32 sample_rate_ = 48000;
    u32 voice_count_ = 0;
    MixVoice voices_[kAudioMaxVoices];
    MixVoice tails_[kMaxTails];
    MixStream streams_[kStreamCount];
    StreamRing* rings_ = nullptr;

    AudioListener listener_;
    f32 master_target_ = 1.0f, sfx_target_ = 1.0f, music_target_ = 1.0f;
    f32 master_ = 1.0f, sfx_ = 1.0f, music_ = 1.0f;
    f32 limiter_env_ = 0.0f;
    bool globals_received_ = false;

    // Derived constants (init).
    f32 start_env_rate_ = 0.0f;
    f32 stop_env_rate_ = 0.0f;
    f32 occlusion_step_ = 0.0f;  // per frame
    f32 rear_step_ = 0.0f;
    f32 bus_step_ = 0.0f;
    f32 rear_coef_ = 1.0f;       // one-pole coefficient at kRearCutoffHz
    f32 occlusion_coef_ = 1.0f;  // per pole of the 2-pole occlusion filter
    f32 limiter_attack_ = 1.0f;
    f32 limiter_release_ = 0.0f;

    // Scratch (audio thread only).
    f32 sfx_bus_[kMixBlockFrames * 2] = {};
    f32 music_bus_[kMixBlockFrames * 2] = {};
    f32 fetch_buf_[kMixBlockFrames * 2] = {};

    // std::atomic default construction value-initialises (C++20).
    std::atomic<u32> finished_gen_[kAudioMaxVoices];
    std::atomic<f32> published_gain_[kAudioMaxVoices];
    std::atomic<u32> stream_idle_gen_[kStreamCount];
    std::atomic<u32> fence_ack_{0};
    Stats stats_;
};

// ---------------------------------------------------------------------------
// Main-thread state (audio.cpp owns it; other TUs reach it through state())
// ---------------------------------------------------------------------------

struct SoundData {
    SoundInfo info;
    i16* pcm = nullptr;  // mem_alloc(MemTag::AudioSfx), info.frames * info.channels
};

struct VoiceRecord {
    u32 generation = 0;  // 24-bit, never 0 once used
    bool active = false;
    bool params_dirty = false;
    bool stop_pending = false;
    bool positional = false;
    bool loop = false;
    SoundClass sound_class = SoundClass::World;
    i32 steal_key = 0;
    u32 entity = 0;
    i32 channel = 0;
    Vec3 position;
    f32 volume = 1.0f;       // effective: params volume x definition volume
    f32 def_volume = 1.0f;   // definition volume (sound_set_volume keeps it)
    f32 pitch = 1.0f;
    f32 radius = 0.0f;
    f32 occlusion = 0.0f;
    u64 start_order = 0;
    u32 dirty_flags = 0;
};

struct StreamProducer;  // audio_stream.cpp

struct AudioState {
    bool initialized = false;
    bool device_running = false;
    bool realtime_null = false;
    bool focused = true;
    AudioConfig config;

    Mixer* mixer = nullptr;
    StreamRing rings[kStreamCount];
    f32* ring_memory = nullptr;
    void* context = nullptr;  // ma_context* (audio.cpp)
    void* device = nullptr;   // ma_device*

    // Sounds and definitions (load-time containers).
    Array<SoundData> sounds{MemTag::AudioSfx};
    HashMap<u64, u32> sound_by_path{MemTag::AudioSfx};
    Array<SoundDef> defs{MemTag::AudioSfx};
    HashMap<u64, u32> def_by_name{MemTag::AudioSfx};

    // Voices (main-thread view).
    VoiceRecord records[kAudioMaxVoices];
    u64 next_start_order = 1;
    AudioListener listener;
    bool listener_dirty = true;
    bool globals_dirty = true;
    bool stop_all_pending = false;
    f32 last_master = -1.0f, last_sfx = -1.0f, last_music = -1.0f;

    // Occlusion.
    AudioOcclusionFn occlusion_fn = nullptr;
    void* occlusion_user = nullptr;
    f64 last_occlusion_time = -1.0e9;
    bool occlusion_forced = true;

    // Null realtime clock / device watchdog.
    f64 last_update_time = -1.0;
    f64 frame_accumulator = 0.0;
    u64 watchdog_callbacks = 0;
    f64 watchdog_time = 0.0;

    // Fence ids for synchronisation with the mixer.
    u32 next_fence = 1;

    // Streams (audio_stream.cpp).
    StreamProducer* producers[kStreamCount] = {};

    // Main-thread statistics.
    u64 plays = 0;
    u64 steals = 0;
    u64 dropped = 0;
    u64 queue_full = 0;
    f64 last_queue_warning = -1.0e9;
};

AudioState& state();

// Posts a command; counts and (rate-limited) logs a full queue.
bool post_command(const Command& cmd);
// Waits until the mixer has applied every command posted so far (device:
// fence with timeout; null device: processes the queue directly).
void sync_mixer();

// audio_sound.cpp
void sounds_free_all();  // frees PCM and the cache (mixer must not reference it)
void defs_clear();
const SoundData* sound_data(SoundId id);

// audio_stream.cpp
void streams_init();      // after the rings exist
void streams_shutdown();  // frees decoders and file blobs
void streams_refill();    // main thread: decode into the rings
void streams_flush_pending();
void streams_restart();   // after a mixer reset: rings rewound, running streams re-posted

}  // namespace grim::audio_detail
