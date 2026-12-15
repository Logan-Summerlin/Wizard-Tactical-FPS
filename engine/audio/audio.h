// Grimoire audio v1 (PROJECT_PLAN 12, ADR-0009). Full guide: docs/design/audio.md.
//
//   grim::AudioConfig config;                       // 48 kHz stereo, snd_voices voices
//   config.null_device = grim::cmdline_has("-nosound");
//   config.null_device_realtime = true;              // headless game: advance with wall time
//   grim::audio_init(config);                        // never fails hard: falls back to a null device
//   grim::sound_defs_load("sounds/sounds.gdf");      // parses + precaches every definition
//   grim::audio_set_occlusion_fn(&trace_occlusion, world);
//   ...
//   grim::SoundDefId step = grim::sound_def_find("player/footstep_stone1");   // at load time
//   grim::VoiceHandle h = grim::sound_play(step, grim::PlayParams::at(origin));
//   ...
//   grim::audio_update(listener);                    // once per frame, main thread
//   ...
//   grim::audio_shutdown();
//
// Threading
//   Every function here is MAIN-THREAD ONLY. The mixer runs in the device
//   callback on the audio thread; the main thread talks to it through a
//   lock-free SPSC command queue and reads its published state (finished
//   voices, effective gains, stream positions, statistics) through atomics.
//   The callback never locks, logs or allocates.
//
// Voices
//   A fixed pool (snd_voices, 16..64, default 48; 32 on the Low preset) is
//   allocated by the main thread when a sound starts, so a VoiceHandle is
//   valid immediately. When the pool is full the new sound steals the voice
//   with the lowest (class rank, priority), then the quietest estimated gain,
//   then the oldest start; objective voices are never stolen, and a sound
//   never steals a voice that outranks it (it is dropped instead). Stolen and
//   stopped voices fade out over 10 ms on the audio thread (no clicks).
//
// Offline mixing (tests, tools)
//   audio_init with null_device = true (and null_device_realtime = false)
//   opens no device; audio_mix_offline() then renders the exact mixer output
//   synchronously on the calling thread, so tests are deterministic.
#pragma once

#include <string_view>

#include "engine/audio/audio_spatial.h"
#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "engine/core/math_angles.h"
#include "engine/core/math_vec.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

// ---------------------------------------------------------------------------
// Cvars (registered by engine/audio)
// ---------------------------------------------------------------------------
//   volume              master volume 0..1 (ARCHIVE, default 0.8)
//   snd_sfxvolume       sound effects and ambience bus 0..1 (ARCHIVE, 1)
//   snd_musicvolume     music bus 0..1 (ARCHIVE, 0.6)
//   snd_mute_unfocused  1 = silence while the window is unfocused (ARCHIVE, 1)
//   snd_voices          voice pool size 16..64 (ARCHIVE, 48; applied by audio_init / snd_restart)
//   snd_period_ms       device period in ms 2..50 (ARCHIVE, 10; applied by audio_init / snd_restart)
//   snd_occlusion       0/1 run occlusion queries (ARCHIVE, 1)
extern Cvar snd_volume;  // registered as "volume"
extern Cvar snd_sfxvolume;
extern Cvar snd_musicvolume;
extern Cvar snd_mute_unfocused;
extern Cvar snd_voices;
extern Cvar snd_period_ms;
extern Cvar snd_occlusion;

// ---------------------------------------------------------------------------
// Limits
// ---------------------------------------------------------------------------
inline constexpr u32 kAudioMaxVoices = 64;
inline constexpr u32 kAudioMinVoices = 1;     // AudioConfig::voices (the cvar enforces 16..64)
inline constexpr u32 kAudioMaxSounds = 4096;  // loaded sound assets
inline constexpr u32 kAudioMaxSoundDefs = 4096;
inline constexpr u32 kAudioCommandQueueCapacity = 1024;
// Longest decoded sound effect (frames at the device rate): 10 minutes at 48 kHz.
inline constexpr u32 kAudioMaxSoundFrames = 48000u * 600u;
// Streaming ring per stream (frames, stereo f32): ~0.68 s at 48 kHz, kept
// half full in steady state (the other half buffers a track switch).
inline constexpr u32 kAudioStreamRingFrames = 32768;
inline constexpr f32 kAudioMinPitch = 0.05f;
inline constexpr f32 kAudioMaxPitch = 8.0f;
// Occlusion queries per second (audio_update).
inline constexpr f32 kAudioOcclusionHz = 15.0f;

// ---------------------------------------------------------------------------
// Initialisation
// ---------------------------------------------------------------------------

struct AudioConfig {
    u32 sample_rate = 48000;  // mixer and device rate; sounds are resampled to it at load
    u32 channels = 2;         // output channels: only stereo is supported in v1
    u32 voices = 0;           // 0 = snd_voices; otherwise clamped to [1, 64] (tests)
    // No output device (headless, CI, -nosound). Nothing is opened; the mixer
    // only advances through audio_mix_offline() or, with null_device_realtime,
    // by wall-clock time in audio_update() (voices finish, nothing is mixed).
    bool null_device = false;
    bool null_device_realtime = false;
    u32 period_ms = 0;  // device period; 0 = snd_period_ms
    u32 periods = 2;    // device periods (buffer = period_ms * periods)
    // Tests only: open miniaudio's silent "null" backend as the output device
    // (a real callback thread at real-time pace, no hardware). Normally that
    // backend is excluded so a missing device falls back to our null device.
    bool use_null_backend = false;
};

// Opens the playback device (f32 stereo, miniaudio) whose callback runs the
// mixer. If no device can be opened, logs a warning and continues with a
// realtime null device: audio_init only fails for invalid arguments or when
// the mixer memory cannot be allocated. Re-initialises when already running
// (sounds and definitions are unloaded).
Status audio_init(const AudioConfig& config);
// Stops the device and frees every sound, definition and stream.
void audio_shutdown();
bool audio_initialized();
// True when a real output device is running (false for null devices).
bool audio_has_device();
// Effective configuration (voices, period resolved; null_device set after a fallback).
const AudioConfig& audio_config();
// snd_restart: re-opens the device with the current cvars (snd_voices,
// snd_period_ms). Loaded sounds and definitions are kept; playing voices
// stop; music and ambience streams continue.
Status audio_restart();

// Once per frame on the main thread, after the camera is final: pushes the
// listener and the bus volumes to the mixer, runs occlusion queries at 15 Hz
// (and for every new positional sound at sound_play), retries commands that
// did not fit in the queue, refills the music/ambience stream buffers and
// reconciles finished voices. The listener basis is re-normalised.
void audio_update(const AudioListener& listener);
// Listener from a view origin and view angles (angle_vectors).
AudioListener audio_listener_from_angles(Vec3 position, const Angles& angles);
// Window focus (from the platform layer); with snd_mute_unfocused the
// master bus fades to silence while unfocused.
void audio_set_focused(bool focused);

// Occlusion query: returns 0 (clear line) .. 1 (fully occluded) for a
// listener and a source position, typically from 1-3 BSP traces. Called on
// the main thread by audio_update (15 Hz per audible positional voice) and
// by sound_play. nullptr disables occlusion.
using AudioOcclusionFn = f32 (*)(Vec3 listener, Vec3 source, void* user);
void audio_set_occlusion_fn(AudioOcclusionFn fn, void* user);
// Makes the next audio_update run the occlusion queries regardless of the
// 15 Hz timer (tests, teleports).
void audio_request_occlusion_update();

// Null device only: renders `frames` frames of interleaved stereo f32 into
// `out_interleaved` by running the mixer synchronously on the calling thread
// (stream buffers are refilled between internal chunks). Returns false (and
// writes nothing) when a real device is running or audio is not initialised.
bool audio_mix_offline(f32* out_interleaved, u32 frames);

struct AudioStats {
    bool device = false;  // a real output device is running
    u32 sample_rate = 0;
    u32 voice_capacity = 0;        // pool size
    u32 voices_active = 0;         // main-thread view (playing, not yet finished)
    u32 mixer_voices = 0;          // voices the mixer processed in its last callback (incl. fading tails)
    u32 mixer_voices_audible = 0;  // ... of which audible (not virtual)
    u32 sound_count = 0;           // loaded sound assets
    u64 sound_bytes = 0;           // decoded PCM bytes (MemTag::AudioSfx)
    u64 plays = 0;                 // voices started
    u64 steals = 0;                // voices stolen for a new sound
    u64 dropped = 0;               // plays refused (pool full of higher-ranked voices, inaudible, ...)
    u64 queue_full = 0;            // commands that did not fit in the queue (retried or dropped)
    u64 tail_overflows = 0;        // fade-out tails cut short because all tails were busy
    u64 stream_underruns = 0;      // mixer blocks that found a stream buffer empty
    u64 callbacks = 0;             // mixer callbacks (device) or offline/silent chunks
    u32 last_callback_frames = 0;
    f32 mix_ms_last = 0.0f;  // CPU time of the last callback
    f32 mix_ms_avg = 0.0f;   // average since init
    f32 mix_ms_max = 0.0f;   // maximum since init
};
AudioStats audio_stats();

// ---------------------------------------------------------------------------
// Sound assets
// ---------------------------------------------------------------------------

struct SoundId {
    u32 value = 0;  // 0 = invalid
    constexpr bool valid() const { return value != 0; }
    constexpr bool operator==(const SoundId&) const = default;
};

struct SoundInfo {
    FixedString<128> path;  // normalised virtual path (or the memory name)
    u32 frames = 0;         // at the device rate
    u32 channels = 0;       // 1 or 2
    u32 source_rate = 0;    // sample rate of the file
    u32 source_channels = 0;
    u64 bytes = 0;  // decoded PCM bytes
};

// Loads (or returns the cached) sound at a virtual path: the whole file is
// read through the VFS and decoded with miniaudio (WAV, FLAC, MP3, Ogg
// Vorbis) to 16-bit PCM at the device rate, mono or stereo (more channels
// are downmixed to stereo). Load-time API. Returns an invalid id (and logs
// an error) on failure; sound_try_load returns the error instead.
SoundId sound_load(std::string_view path);
Result<SoundId> sound_try_load(std::string_view path);
// Decodes an in-memory file (tools, tests). `name` is the cache key.
Result<SoundId> sound_load_memory(std::string_view name, const void* data, usize size);
// nullptr for invalid ids.
const SoundInfo* sound_info(SoundId id);
u32 sound_count();
// Stops every voice (immediately, synchronised with the mixer) and frees all
// decoded sounds. Definitions stay but lose their sounds until
// sound_defs_precache() runs.
void sound_unload_all();

// ---------------------------------------------------------------------------
// Sound definitions (sounds.gdf)
// ---------------------------------------------------------------------------
//   sound "player/footstep_stone1" { file "sounds/player/footstep_stone1.wav"
//       volume 0.90  loop false  audible 1100  class footstep  priority 8 }

struct SoundDefId {
    u32 value = 0;  // 0 = invalid
    constexpr bool valid() const { return value != 0; }
    constexpr bool operator==(const SoundDefId&) const = default;
};

struct SoundDef {
    FixedString<64> name;                 // lower case
    FixedString<128> file;                // virtual path of the sound file
    SoundId sound;                        // invalid until precached (or when the file failed)
    f32 volume = 1.0f;                    // linear 0..4
    f32 audible = kDefaultAudibleRadius;  // audible radius in units; 0 = 2D/local
    bool loop = false;
    SoundClass sound_class = SoundClass::World;
    i32 priority = kSoundPriorityDefault;  // 0..10, higher = more important
};

// Parses a definitions file (later definitions with the same name replace
// earlier ones, also across files). With `precache`, every definition's file
// is loaded now (missing or broken files are logged and leave the definition
// silent). Fails only when the file cannot be read or parsed.
Status sound_defs_load(std::string_view path, bool precache = true);
// Loads the sounds of every definition that has none yet.
void sound_defs_precache();
// Case-insensitive lookup; invalid id when unknown.
SoundDefId sound_def_find(std::string_view name);
const SoundDef* sound_def_get(SoundDefId id);
u32 sound_def_count();

// ---------------------------------------------------------------------------
// Playback
// ---------------------------------------------------------------------------

struct VoiceHandle {
    u32 value = 0;  // 0 = invalid; (generation << 8) | (slot + 1)
    constexpr bool valid() const { return value != 0; }
    constexpr bool operator==(const VoiceHandle&) const = default;
};

struct PlayParams {
    Vec3 position;                               // world position (positional sounds)
    bool positional = false;                     // false = 2D/UI (no distance, pan or occlusion)
    f32 volume = 1.0f;                           // multiplies the definition volume (0..16)
    f32 pitch = 1.0f;                            // playback-rate ratio (0.05..8), linear interpolation
    f32 radius = -1.0f;                          // audible radius override (< 0: definition / 1000 u; 0: 2D)
    bool loop = false;                           // loop (in addition to the definition's loop flag)
    i32 priority = -1;                           // 0..10 override (< 0: definition / 5)
    SoundClass sound_class = SoundClass::Count;  // override (Count: definition / World)
    // 'One sound per entity channel' (Quake style): with entity != 0 and
    // channel != 0 the new sound replaces the voice playing on that pair.
    // sound_stop_entity(entity) stops every voice of the entity.
    u32 entity = 0;
    i32 channel = 0;

    static PlayParams at(Vec3 world_position) {
        PlayParams p;
        p.position = world_position;
        p.positional = true;
        return p;
    }
    static PlayParams ui() { return PlayParams(); }
};

// Starts a sound. Never loads files: a definition whose sound is not loaded
// plays nothing (warned once). Returns an invalid handle when audio is not
// initialised, the sound is invalid, the request is dropped by voice
// stealing rules or the command queue is full.
VoiceHandle sound_play(SoundDefId def, const PlayParams& params = PlayParams());
VoiceHandle sound_play(SoundId sound, const PlayParams& params = PlayParams());
// Fades the voice out (10 ms). Invalid or finished handles are ignored.
void sound_stop(VoiceHandle handle);
// Moves a positional voice (ignored for 2D voices and non-finite positions).
// Parameter changes reach the mixer through the queue; if it is full they are
// kept and re-sent by the next audio_update.
void sound_set_position(VoiceHandle handle, Vec3 position);
// Same scale as PlayParams::volume (0..16); the definition volume still applies.
void sound_set_volume(VoiceHandle handle, f32 volume);
void sound_set_pitch(VoiceHandle handle, f32 pitch);  // 0.05..8
// True from sound_play until the voice is stopped, stolen or (one-shots) ends.
bool sound_is_playing(VoiceHandle handle);
// Gain the mixer applied in its last callback (envelope x volume x distance x
// occlusion, before bus volumes); 0 when not playing.
f32 sound_effective_gain(VoiceHandle handle);
void sound_stop_all();
void sound_stop_entity(u32 entity);

// ---------------------------------------------------------------------------
// Streams: one music stream and one ambience stream
// ---------------------------------------------------------------------------
// The compressed file (Ogg Vorbis, WAV, FLAC, MP3) is read into
// MemTag::AudioStream memory and decoded on the main thread by audio_update
// into a ring buffer the mixer consumes. Starting a stream while one plays
// crossfades: the old one fades out (10 ms) before the new one starts.
// Music plays on the music bus (snd_musicvolume), ambience on the sfx bus.

Status music_play(std::string_view path, bool loop = true);
void music_stop(f32 fade_seconds = 0.25f);
void music_set_volume(f32 volume);  // 0..4, default 1
bool music_is_playing();

Status ambience_play(std::string_view path, bool loop = true);
void ambience_stop(f32 fade_seconds = 0.25f);
void ambience_set_volume(f32 volume);
bool ambience_is_playing();

// Console commands (registered by engine/audio):
//   play <def name | sound path>   plays a sound in 2D
//   stopsound                      stops every sound effect voice
//   music <path> | music stop      plays/stops the music stream
//   snd_list                       loaded sounds and their memory
//   snd_stats                      voices, steals, drops, queue, mixer CPU time
//   snd_restart                    re-opens the device (snd_voices, snd_period_ms)

}  // namespace grim
