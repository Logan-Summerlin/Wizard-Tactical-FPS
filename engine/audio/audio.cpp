// engine/audio: initialisation, the miniaudio device, voice allocation and
// stealing, the playback API, audio_update, offline mixing, console commands
// and cvars. Everything here runs on the main thread; the device callback
// only calls Mixer::render (audio_mixer.cpp).
#include <cmath>
#include <cstring>

#include "engine/audio/audio_internal.h"
#include "engine/audio/audio_ma.h"
#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/fs/fs.h"

namespace grim {

// ---------------------------------------------------------------------------
// Cvars
// ---------------------------------------------------------------------------

Cvar snd_volume("volume", "0.8", CVAR_ARCHIVE, "Master volume (0..1)", 0.0f, 1.0f);
Cvar snd_sfxvolume("snd_sfxvolume", "1", CVAR_ARCHIVE, "Sound effects and ambience volume (0..1)", 0.0f, 1.0f);
Cvar snd_musicvolume("snd_musicvolume", "0.6", CVAR_ARCHIVE, "Music volume (0..1)", 0.0f, 1.0f);
Cvar snd_mute_unfocused("snd_mute_unfocused", "1", CVAR_ARCHIVE, "Mute audio while the window is unfocused", 0.0f,
                        1.0f);
Cvar snd_voices("snd_voices", "48", CVAR_ARCHIVE, "Mixer voices, 16..64 (applied by snd_restart)", 16.0f, 64.0f);
Cvar snd_period_ms("snd_period_ms", "10", CVAR_ARCHIVE, "Audio device period in ms (applied by snd_restart)", 2.0f,
                   50.0f);
Cvar snd_occlusion("snd_occlusion", "1", CVAR_ARCHIVE, "Trace-based occlusion of positional sounds", 0.0f, 1.0f);

namespace audio_detail {

namespace {

AudioState g_state;
// The configuration passed to audio_init: snd_restart re-resolves it with the
// current cvars (voices/period 0 = cvar) and retries a device that failed.
AudioConfig g_requested;
bool g_requested_null = false;  // the caller asked for a null device

constexpr u32 kGenerationMask = 0xFFFFFFu;
constexpr f64 kQueueWarningInterval = 5.0;
constexpr f64 kSyncTimeoutSeconds = 0.5;
constexpr f64 kWatchdogSeconds = 2.0;
constexpr u32 kOfflineChunkFrames = 1024;

VoiceHandle make_handle(u32 slot, u32 generation) { return VoiceHandle{(generation << 8) | (slot + 1u)}; }

bool split_handle(VoiceHandle h, u32* slot, u32* generation) {
    if (!h.valid() || !g_state.mixer) return false;
    const u32 s = (h.value & 0xFFu);
    if (s == 0 || s > g_state.mixer->voice_count()) return false;
    *slot = s - 1;
    *generation = h.value >> 8;
    return true;
}

// Marks the record inactive when the mixer reports its voice finished.
void reconcile(u32 slot) {
    VoiceRecord& rec = g_state.records[slot];
    if (rec.active && g_state.mixer->finished_generation(slot) == rec.generation) rec.active = false;
}

VoiceRecord* active_record(VoiceHandle h, u32* slot_out = nullptr) {
    u32 slot = 0, gen = 0;
    if (!g_state.initialized || !split_handle(h, &slot, &gen)) return nullptr;
    VoiceRecord& rec = g_state.records[slot];
    if (rec.generation != gen) return nullptr;
    reconcile(slot);
    if (!rec.active) return nullptr;
    if (slot_out) *slot_out = slot;
    return &rec;
}

f32 sanitize(f32 v, f32 lo, f32 hi, f32 fallback) {
    if (!(v == v)) return fallback;
    return v < lo ? lo : (v > hi ? hi : v);
}

// Main-thread estimate of a voice's gain (stealing): volume x distance x occlusion.
f32 estimate_gain(bool positional, Vec3 position, f32 radius, SoundClass cls, f32 volume, f32 occlusion) {
    if (!positional) return volume;
    const f32 d = distance(position, g_state.listener.position);
    return volume * sound_distance_gain(d, radius, cls) * sound_occlusion_gain(occlusion);
}

f32 record_gain(const VoiceRecord& rec) {
    return estimate_gain(rec.positional, rec.position, rec.radius, rec.sound_class, rec.volume, rec.occlusion);
}

f32 query_occlusion(Vec3 source) {
    if (!g_state.occlusion_fn || !snd_occlusion.b()) return 0.0f;
    const f32 o = g_state.occlusion_fn(g_state.listener.position, source, g_state.occlusion_user);
    return sanitize(o, 0.0f, 1.0f, 0.0f);
}

bool post_params(u32 slot, VoiceRecord& rec, u32 flags) {
    Command c;
    c.type = Cmd::Params;
    c.slot = static_cast<u8>(slot);
    c.generation = rec.generation;
    c.flags = flags;
    c.position = rec.position;
    c.volume = rec.volume;
    c.pitch = rec.pitch;
    c.occlusion = rec.occlusion;
    if (post_command(c)) return true;
    rec.params_dirty = true;
    rec.dirty_flags |= flags;
    return false;
}

void update_params(VoiceHandle h, u32 flag) {
    u32 slot = 0;
    VoiceRecord* rec = active_record(h, &slot);
    if (!rec) return;
    // Fold earlier undelivered changes into this command.
    const u32 flags = flag | (rec->params_dirty ? rec->dirty_flags : 0u);
    if (post_params(slot, *rec, flags)) {
        rec->params_dirty = false;
        rec->dirty_flags = 0;
    }
}

void post_stop(u32 slot, VoiceRecord& rec) {
    Command c;
    c.type = Cmd::Stop;
    c.slot = static_cast<u8>(slot);
    c.generation = rec.generation;
    rec.stop_pending = !post_command(c);
}

// Posts a command the caller cannot afford to lose (sync points). Null
// devices: the main thread is the consumer, so it drains the queue itself.
bool post_blocking(const Command& cmd) {
    Mixer& m = *g_state.mixer;
    if (m.post(cmd)) return true;
    if (!g_state.device_running) {
        m.process_commands();
        return m.post(cmd);
    }
    const f64 deadline = time_seconds() + kSyncTimeoutSeconds;
    while (time_seconds() < deadline) {
        sleep_ms(1);
        if (m.post(cmd)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Device
// ---------------------------------------------------------------------------

void device_callback(ma_device* device, void* output, const void* input, ma_uint32 frames) {
    GRIM_UNUSED(input);
    Mixer* mixer = static_cast<Mixer*>(device->pUserData);
    if (mixer && output) mixer->render(static_cast<f32*>(output), frames);
}

void close_device() {
    if (g_state.device) {
        ma_device_uninit(static_cast<ma_device*>(g_state.device));  // stops and joins the audio thread
        mem_free(g_state.device);
        g_state.device = nullptr;
    }
    if (g_state.context) {
        ma_context_uninit(static_cast<ma_context*>(g_state.context));
        mem_free(g_state.context);
        g_state.context = nullptr;
    }
    g_state.device_running = false;
}

Status open_device() {
    const AudioConfig& cfg = g_state.config;
    ma_backend enabled[MA_BACKEND_COUNT];
    size_t enabled_count = 0;
    if (ma_get_enabled_backends(enabled, MA_BACKEND_COUNT, &enabled_count) != MA_SUCCESS) {
        return make_error(ErrorCode::Unsupported, "no audio backends");
    }
    // Never let miniaudio pick its silent "null" backend: a missing device
    // must fall back to our own null device (cheaper, deterministic).
    ma_backend backends[MA_BACKEND_COUNT];
    u32 count = 0;
    for (size_t i = 0; i < enabled_count; ++i) {
        const bool is_null = enabled[i] == ma_backend_null;
        if (enabled[i] == ma_backend_custom || is_null != cfg.use_null_backend) continue;
        backends[count++] = enabled[i];
    }
    if (count == 0) return make_error(ErrorCode::Unsupported, "no audio backends");

    ma_context* context = static_cast<ma_context*>(mem_alloc(sizeof(ma_context), alignof(ma_context), MemTag::AudioStream));
    ma_device* device = static_cast<ma_device*>(mem_alloc(sizeof(ma_device), alignof(ma_device), MemTag::AudioStream));
    if (!context || !device) {
        mem_free(context);
        mem_free(device);
        return make_error(ErrorCode::OutOfMemory, "audio device");
    }
    ma_context_config ccfg = ma_context_config_init();
    ccfg.allocationCallbacks = ma_callbacks(MemTag::AudioStream);
    ccfg.threadPriority = ma_thread_priority_highest;
    ccfg.pulse.pApplicationName = "Grimoire";
    ma_result r = ma_context_init(backends, count, &ccfg, context);
    if (r != MA_SUCCESS) {
        mem_free(context);
        mem_free(device);
        return make_error(ErrorCode::Unsupported, "audio context: %s", ma_result_description(r));
    }
    ma_device_config dcfg = ma_device_config_init(ma_device_type_playback);
    dcfg.playback.format = ma_format_f32;
    dcfg.playback.channels = 2;
    dcfg.sampleRate = cfg.sample_rate;
    dcfg.periodSizeInMilliseconds = cfg.period_ms;
    dcfg.periods = cfg.periods;
    dcfg.performanceProfile = ma_performance_profile_low_latency;
    dcfg.noPreSilencedOutputBuffer = MA_TRUE;  // the mixer writes every frame
    dcfg.noClip = MA_TRUE;                     // the mixer limits and soft-clips
    dcfg.dataCallback = &device_callback;
    dcfg.pUserData = g_state.mixer;
    r = ma_device_init(context, &dcfg, device);
    if (r != MA_SUCCESS) {
        ma_context_uninit(context);
        mem_free(context);
        mem_free(device);
        return make_error(ErrorCode::Unsupported, "audio device: %s", ma_result_description(r));
    }
    g_state.context = context;
    g_state.device = device;
    r = ma_device_start(device);
    if (r != MA_SUCCESS) {
        close_device();
        return make_error(ErrorCode::Unsupported, "audio device start: %s", ma_result_description(r));
    }
    g_state.device_running = true;
    g_state.watchdog_callbacks = 0;
    g_state.watchdog_time = time_seconds();
    log_info("audio: %s device '%s', %u Hz, %u ms x %u periods, %u voices", ma_get_backend_name(context->backend),
             device->playback.name, cfg.sample_rate, cfg.period_ms, cfg.periods, g_state.mixer->voice_count());
    return {};
}

// Opens the configured output; on failure falls back to a realtime null device.
void start_output() {
    g_state.device_running = false;
    if (g_requested_null) {
        g_state.config.null_device = true;
        g_state.realtime_null = g_state.config.null_device_realtime;
        log_info("audio: null device (%s), %u Hz, %u voices",
                 g_state.realtime_null ? "realtime" : "offline", g_state.config.sample_rate, g_state.mixer->voice_count());
        return;
    }
    Status st = open_device();
    if (!st) {
        log_warn("audio: %s; continuing without sound output", st.error().message);
        g_state.config.null_device = true;
        g_state.realtime_null = true;
        return;
    }
    g_state.config.null_device = false;
    g_state.realtime_null = false;
}

void reset_records() {
    for (VoiceRecord& rec : g_state.records) {
        const u32 gen = rec.generation;
        rec = VoiceRecord();
        rec.generation = gen;  // generations keep counting so old handles stay invalid
    }
    g_state.stop_all_pending = false;
}

void resolve_config(const AudioConfig& in, AudioConfig* out) {
    *out = in;
    if (out->channels != 2) {
        log_warn("audio: %u output channels requested; only stereo is supported", in.channels);
        out->channels = 2;
    }
    out->voices = in.voices ? (in.voices > kAudioMaxVoices ? kAudioMaxVoices : in.voices)
                            : static_cast<u32>(snd_voices.i());
    if (out->voices < kAudioMinVoices) out->voices = kAudioMinVoices;
    if (out->voices > kAudioMaxVoices) out->voices = kAudioMaxVoices;
    out->period_ms = in.period_ms ? (in.period_ms < 2 ? 2 : (in.period_ms > 100 ? 100 : in.period_ms))
                                  : static_cast<u32>(snd_period_ms.i());
    out->periods = in.periods == 0 ? 2 : (in.periods > 8 ? 8 : in.periods);
}

void push_globals(bool force) {
    const bool muted = snd_mute_unfocused.b() && !g_state.focused;
    const f32 master = muted ? 0.0f : snd_volume.f();
    const f32 sfx = snd_sfxvolume.f();
    const f32 music = snd_musicvolume.f();
    if (!force && !g_state.globals_dirty && master == g_state.last_master && sfx == g_state.last_sfx &&
        music == g_state.last_music) {
        return;
    }
    Command c;
    c.type = Cmd::Globals;
    c.volume = master;
    c.pitch = sfx;
    c.radius = music;
    g_state.globals_dirty = !post_command(c);
    if (!g_state.globals_dirty) {
        g_state.last_master = master;
        g_state.last_sfx = sfx;
        g_state.last_music = music;
    }
}

void push_listener() {
    Command c;
    c.type = Cmd::Listener;
    c.position = g_state.listener.position;
    c.forward = g_state.listener.forward;
    c.right = g_state.listener.right;
    c.up = g_state.listener.up;
    g_state.listener_dirty = !post_command(c);
}

i32 find_free_slot() {
    const u32 n = g_state.mixer->voice_count();
    for (u32 slot = 0; slot < n; ++slot) {
        reconcile(slot);
        if (!g_state.records[slot].active) return static_cast<i32>(slot);
    }
    return -1;
}

// Lowest (steal key, estimated gain, start order) among the voices a new
// sound with `key` may replace; -1 when every voice outranks it, is an
// objective, or the best candidate of equal rank is louder than the new one.
i32 choose_victim(i32 key, f32 new_gain) {
    const u32 n = g_state.mixer->voice_count();
    i32 best = -1;
    i32 best_key = 0;
    f32 best_gain = 0.0f;
    u64 best_order = 0;
    for (u32 slot = 0; slot < n; ++slot) {
        const VoiceRecord& rec = g_state.records[slot];
        if (!rec.active || rec.sound_class == SoundClass::Objective || rec.steal_key > key) continue;
        const f32 g = record_gain(rec);
        const bool better = best < 0 || rec.steal_key < best_key ||
                            (rec.steal_key == best_key && (g < best_gain || (g == best_gain && rec.start_order < best_order)));
        if (better) {
            best = static_cast<i32>(slot);
            best_key = rec.steal_key;
            best_gain = g;
            best_order = rec.start_order;
        }
    }
    if (best >= 0 && best_key == key && new_gain < best_gain) return -1;
    return best;
}

VoiceHandle play(const SoundData& sound, const SoundDef* def, const PlayParams& p) {
    AudioState& s = g_state;
    const SoundClass cls = p.sound_class < SoundClass::Count ? p.sound_class : (def ? def->sound_class : SoundClass::World);
    i32 priority = p.priority >= 0 ? p.priority : (def ? def->priority : kSoundPriorityDefault);
    priority = priority > kSoundPriorityMax ? kSoundPriorityMax : priority;
    const f32 radius = p.radius >= 0.0f ? sanitize(p.radius, 0.0f, 1.0e6f, kDefaultAudibleRadius)
                                        : (def ? def->audible : kDefaultAudibleRadius);
    const bool positional = p.positional && radius > 0.0f;
    const f32 def_volume = def ? def->volume : 1.0f;
    const f32 volume = sanitize(p.volume, 0.0f, 16.0f, 1.0f) * def_volume;
    const f32 pitch = sanitize(p.pitch, kAudioMinPitch, kAudioMaxPitch, 1.0f);
    const bool loop = p.loop || (def && def->loop);
    if (positional && !is_finite(p.position)) {
        ++s.dropped;
        return VoiceHandle{};
    }
    // First occlusion query now (skipped for sources already out of range).
    const bool in_range = positional && distance(p.position, s.listener.position) < radius;
    const f32 occlusion = in_range ? query_occlusion(p.position) : 0.0f;
    const f32 gain = estimate_gain(positional, p.position, radius, cls, volume, occlusion);
    const i32 key = sound_steal_key(cls, priority);

    // Entity channel replacement: reuse that voice's slot (the mixer fades
    // the old sound out in a tail when the new one starts there).
    i32 slot = -1;
    if (p.entity != 0 && p.channel != 0) {
        const u32 n = s.mixer->voice_count();
        for (u32 i = 0; i < n; ++i) {
            reconcile(i);
            const VoiceRecord& rec = s.records[i];
            if (rec.active && rec.entity == p.entity && rec.channel == p.channel) {
                slot = static_cast<i32>(i);
                break;
            }
        }
    }
    bool stealing = false;
    if (slot < 0) slot = find_free_slot();
    if (slot < 0) {
        if (!loop && !(gain > 0.0f)) {  // an inaudible one-shot never steals
            ++s.dropped;
            return VoiceHandle{};
        }
        slot = choose_victim(key, gain);
        if (slot < 0) {
            ++s.dropped;
            return VoiceHandle{};
        }
        stealing = true;
    }

    VoiceRecord& rec = s.records[slot];
    u32 gen = (rec.generation + 1u) & kGenerationMask;
    if (gen == 0) gen = 1;

    Command c;
    c.type = Cmd::Play;
    c.slot = static_cast<u8>(slot);
    c.channels = static_cast<u8>(sound.info.channels);
    c.sound_class = static_cast<u8>(cls);
    c.generation = gen;
    c.flags = (loop ? kCmdLoop : 0u) | (positional ? kCmdPositional : 0u);
    c.frames = sound.info.frames;
    c.pcm = sound.pcm;
    c.volume = volume;
    c.pitch = pitch;
    c.radius = positional ? radius : 0.0f;
    c.occlusion = occlusion;
    c.position = positional ? p.position : Vec3();
    if (!post_command(c)) {
        ++s.dropped;
        return VoiceHandle{};
    }

    if (stealing) ++s.steals;
    ++s.plays;
    rec = VoiceRecord();
    rec.generation = gen;
    rec.active = true;
    rec.positional = positional;
    rec.loop = loop;
    rec.sound_class = cls;
    rec.steal_key = key;
    rec.entity = p.entity;
    rec.channel = p.channel;
    rec.position = c.position;
    rec.volume = volume;
    rec.def_volume = def_volume;
    rec.pitch = pitch;
    rec.radius = c.radius;
    rec.occlusion = occlusion;
    rec.start_order = s.next_start_order++;
    return make_handle(static_cast<u32>(slot), gen);
}

void run_occlusion(f64 now) {
    AudioState& s = g_state;
    if (!s.occlusion_fn || !snd_occlusion.b()) return;
    if (!s.occlusion_forced && now - s.last_occlusion_time < 1.0 / kAudioOcclusionHz) return;
    s.occlusion_forced = false;
    s.last_occlusion_time = now;
    const u32 n = s.mixer->voice_count();
    for (u32 slot = 0; slot < n; ++slot) {
        VoiceRecord& rec = s.records[slot];
        if (!rec.active || !rec.positional) continue;
        if (distance(rec.position, s.listener.position) >= rec.radius) continue;  // inaudible: skip the traces
        const f32 occ = query_occlusion(rec.position);
        if (std::fabs(occ - rec.occlusion) < 1e-4f) continue;
        rec.occlusion = occ;
        rec.params_dirty = true;
        rec.dirty_flags |= kCmdSetOcclusion;
    }
}

void flush_pending() {
    AudioState& s = g_state;
    if (s.stop_all_pending) {
        Command c;
        c.type = Cmd::StopAll;
        s.stop_all_pending = !post_command(c);
    }
    const u32 n = s.mixer->voice_count();
    for (u32 slot = 0; slot < n; ++slot) {
        VoiceRecord& rec = s.records[slot];
        if (rec.stop_pending) post_stop(slot, rec);
        if (rec.active && rec.params_dirty && post_params(slot, rec, rec.dirty_flags)) {
            rec.params_dirty = false;
            rec.dirty_flags = 0;
        }
    }
    if (s.listener_dirty) push_listener();
    push_globals(false);
    streams_flush_pending();
}

void advance_null_clock(f64 now) {
    AudioState& s = g_state;
    if (s.last_update_time < 0.0) s.last_update_time = now;
    f64 dt = now - s.last_update_time;
    s.last_update_time = now;
    if (dt < 0.0) dt = 0.0;
    if (dt > 0.25) dt = 0.25;
    s.frame_accumulator += dt * static_cast<f64>(s.config.sample_rate);
    const u32 frames = static_cast<u32>(s.frame_accumulator);
    s.frame_accumulator -= static_cast<f64>(frames);
    if (frames > 0) s.mixer->advance_silent(frames);
}

void watchdog(f64 now) {
    AudioState& s = g_state;
    if (!s.device_running) return;
    const u64 callbacks = s.mixer->stats().callbacks.load(std::memory_order_relaxed);
    if (callbacks != s.watchdog_callbacks) {
        s.watchdog_callbacks = callbacks;
        s.watchdog_time = now;
        return;
    }
    if (now - s.watchdog_time < kWatchdogSeconds) return;
    s.watchdog_time = now;
    ma_device* device = static_cast<ma_device*>(s.device);
    if (ma_device_get_state(device) == ma_device_state_stopped) {
        log_warn("audio: output device stopped; restarting it");
        if (ma_device_start(device) != MA_SUCCESS) log_warn("audio: device restart failed; try snd_restart");
    } else {
        log_warn("audio: output device is not requesting audio (no callback for %.0f s)", kWatchdogSeconds);
    }
}

// ---------------------------------------------------------------------------
// Console
// ---------------------------------------------------------------------------

void cmd_play(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: play <sound definition | sound file>");
        return;
    }
    if (!g_state.initialized) {
        log_warn("play: audio is not initialised");
        return;
    }
    const std::string_view name = args.argv(1);
    const SoundDefId def = sound_def_find(name);
    if (def.valid()) {
        if (!sound_play(def, PlayParams::ui()).valid()) log_warn("play: '%s' did not start", args.argv(1));
        return;
    }
    // A file: as given, under sounds/, with .wav appended when extension-less.
    const bool has_ext = name.rfind('.') != std::string_view::npos &&
                         (name.rfind('/') == std::string_view::npos || name.rfind('.') > name.rfind('/'));
    FixedString<256> candidates[4];
    u32 count = 0;
    candidates[count++].assign(name);
    candidates[count].assign("sounds/");
    candidates[count++].append(name);
    if (!has_ext) {
        for (u32 i = 0; i < 2; ++i) {
            candidates[count] = candidates[i];
            candidates[count++].append(".wav");
        }
    }
    for (u32 i = 0; i < count; ++i) {
        if (!fs_exists(candidates[i].view())) continue;
        const SoundId id = sound_load(candidates[i].view());
        if (id.valid()) sound_play(id, PlayParams::ui());
        return;
    }
    log_warn("play: unknown sound '%s'", args.argv(1));
}

void cmd_stopsound(const CmdArgs&) { sound_stop_all(); }

void cmd_music(const CmdArgs& args) {
    if (args.argc() < 2) {
        log_info("usage: music <file> [noloop] | music stop");
        return;
    }
    if (str_iequal(args.argv(1), "stop")) {
        music_stop();
        return;
    }
    const bool loop = !(args.argc() > 2 && str_iequal(args.argv(2), "noloop"));
    Status st = music_play(args.argv(1), loop);
    if (!st) log_warn("music: %s", st.error().message);
}

void cmd_snd_list(const CmdArgs&) {
    const AudioState& s = g_state;
    u64 total = 0;
    for (u32 i = 0; i < s.sounds.size(); ++i) {
        const SoundInfo& info = s.sounds[i].info;
        const f32 seconds = static_cast<f32>(info.frames) / static_cast<f32>(s.config.sample_rate ? s.config.sample_rate : 1);
        log_info("%4u %7.2fs %s %6u Hz %9llu B  %s", i + 1, static_cast<f64>(seconds), info.channels == 2 ? "st" : "mo",
                 info.source_rate, static_cast<unsigned long long>(info.bytes), info.path.c_str());
        total += info.bytes;
    }
    const MemStats sfx = mem_stats(MemTag::AudioSfx);
    log_info("%u sounds, %.2f MiB PCM; audio.sfx %.2f / %.2f MiB; %u definitions", static_cast<u32>(s.sounds.size()),
             static_cast<f64>(total) / (1024.0 * 1024.0), static_cast<f64>(sfx.current) / (1024.0 * 1024.0),
             static_cast<f64>(sfx.budget) / (1024.0 * 1024.0), static_cast<u32>(s.defs.size()));
}

void cmd_snd_stats(const CmdArgs&) {
    const AudioStats st = audio_stats();
    log_info("audio: %s, %u Hz, voices %u/%u (mixer %u, audible %u)", st.device ? "device" : "null device",
             st.sample_rate, st.voices_active, st.voice_capacity, st.mixer_voices, st.mixer_voices_audible);
    log_info("  plays %llu  steals %llu  dropped %llu  queue full %llu  tail overflows %llu  stream underruns %llu",
             static_cast<unsigned long long>(st.plays), static_cast<unsigned long long>(st.steals),
             static_cast<unsigned long long>(st.dropped), static_cast<unsigned long long>(st.queue_full),
             static_cast<unsigned long long>(st.tail_overflows), static_cast<unsigned long long>(st.stream_underruns));
    log_info("  mixer: %llu callbacks of %u frames, %.3f ms last, %.3f ms avg, %.3f ms max",
             static_cast<unsigned long long>(st.callbacks), st.last_callback_frames, static_cast<f64>(st.mix_ms_last),
             static_cast<f64>(st.mix_ms_avg), static_cast<f64>(st.mix_ms_max));
    log_info("  sounds %u (%.2f MiB)", st.sound_count, static_cast<f64>(st.sound_bytes) / (1024.0 * 1024.0));
}

void cmd_snd_restart(const CmdArgs&) {
    Status st = audio_restart();
    if (!st) log_warn("snd_restart: %s", st.error().message);
}

ConCommand g_cmd_play("play", &cmd_play, "Plays a sound in 2D: play <definition | file>");
ConCommand g_cmd_stopsound("stopsound", &cmd_stopsound, "Stops every sound effect");
ConCommand g_cmd_music("music", &cmd_music, "Plays or stops music: music <file> [noloop] | music stop");
ConCommand g_cmd_snd_list("snd_list", &cmd_snd_list, "Lists loaded sounds and their memory");
ConCommand g_cmd_snd_stats("snd_stats", &cmd_snd_stats, "Voices, steals, drops and mixer CPU time");
ConCommand g_cmd_snd_restart("snd_restart", &cmd_snd_restart, "Re-opens the audio device (snd_voices, snd_period_ms)");

}  // namespace

AudioState& state() { return g_state; }

bool post_command(const Command& cmd) {
    if (!g_state.mixer) return false;
    if (g_state.mixer->post(cmd)) return true;
    ++g_state.queue_full;
    const f64 now = time_seconds();
    if (now - g_state.last_queue_warning > kQueueWarningInterval) {
        g_state.last_queue_warning = now;
        log_warn("audio: command queue full (%u commands); dropping or deferring requests",
                 kAudioCommandQueueCapacity);
    }
    return false;
}

void sync_mixer() {
    AudioState& s = g_state;
    if (!s.initialized || !s.mixer) return;
    if (!s.device_running) {
        s.mixer->process_commands();  // the main thread is the consumer
        return;
    }
    const u32 id = s.next_fence++;
    Command c;
    c.type = Cmd::Fence;
    c.generation = id;
    if (post_blocking(c)) {
        const f64 deadline = time_seconds() + kSyncTimeoutSeconds;
        for (;;) {
            if (static_cast<i32>(s.mixer->fence_ack() - id) >= 0) return;
            if (time_seconds() > deadline) break;
            sleep_ms(1);
        }
    }
    // The device stopped consuming: close it and continue without output.
    log_warn("audio: device did not respond; switching to the null device");
    close_device();
    s.config.null_device = true;
    s.realtime_null = true;
    s.mixer->process_commands();
}

}  // namespace audio_detail

using namespace audio_detail;

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

Status audio_init(const AudioConfig& config) {
    if (g_state.initialized) audio_shutdown();
    if (config.sample_rate < 8000 || config.sample_rate > 192000) {
        return make_error(ErrorCode::InvalidArgument, "audio: unsupported sample rate %u", config.sample_rate);
    }
    AudioState& s = g_state;
    resolve_config(config, &s.config);
    g_requested = config;
    g_requested_null = config.null_device;

    s.mixer = mem_new<Mixer>(MemTag::AudioStream);
    const usize ring_floats = static_cast<usize>(kAudioStreamRingFrames) * 2u;
    s.ring_memory = static_cast<f32*>(mem_alloc(sizeof(f32) * ring_floats * kStreamCount, 64, MemTag::AudioStream));
    if (!s.ring_memory) {
        mem_delete(s.mixer);
        s.mixer = nullptr;
        return make_error(ErrorCode::OutOfMemory, "audio: stream buffers");
    }
    std::memset(s.ring_memory, 0, sizeof(f32) * ring_floats * kStreamCount);
    for (u32 i = 0; i < kStreamCount; ++i) {
        s.rings[i].samples = s.ring_memory + ring_floats * i;
        s.rings[i].write_pos.store(0, std::memory_order_relaxed);
        s.rings[i].read_pos.store(0, std::memory_order_relaxed);
        s.rings[i].end_pos.store(~0ull, std::memory_order_relaxed);
    }
    s.mixer->init(s.config.sample_rate, s.config.voices, s.rings);
    reset_records();
    s.listener = AudioListener();
    s.listener_dirty = true;
    s.globals_dirty = true;
    s.focused = true;
    s.occlusion_forced = true;
    s.last_occlusion_time = -1.0e9;
    s.last_update_time = -1.0;
    s.frame_accumulator = 0.0;
    s.plays = s.steals = s.dropped = s.queue_full = 0;
    s.initialized = true;
    streams_init();

    // Initial state reaches the mixer before the device starts.
    push_listener();
    push_globals(true);
    start_output();
    return {};
}

void audio_shutdown() {
    AudioState& s = g_state;
    if (!s.initialized) return;
    close_device();
    streams_shutdown();
    sounds_free_all();
    defs_clear();
    mem_delete(s.mixer);
    s.mixer = nullptr;
    mem_free(s.ring_memory);
    s.ring_memory = nullptr;
    for (StreamRing& ring : s.rings) ring.samples = nullptr;
    reset_records();
    s.occlusion_fn = nullptr;
    s.occlusion_user = nullptr;
    s.realtime_null = false;
    s.initialized = false;
}

bool audio_initialized() { return g_state.initialized; }
bool audio_has_device() { return g_state.initialized && g_state.device_running; }
const AudioConfig& audio_config() { return g_state.config; }

Status audio_restart() {
    AudioState& s = g_state;
    if (!s.initialized) return make_error(ErrorCode::Internal, "audio is not initialised");
    close_device();  // the mixer has no consumer from here on
    resolve_config(g_requested, &s.config);
    for (u32 i = 0; i < kStreamCount; ++i) {
        s.rings[i].write_pos.store(0, std::memory_order_relaxed);
        s.rings[i].read_pos.store(0, std::memory_order_relaxed);
        s.rings[i].end_pos.store(~0ull, std::memory_order_relaxed);
    }
    s.mixer->init(s.config.sample_rate, s.config.voices, s.rings);
    reset_records();
    s.listener_dirty = true;
    s.globals_dirty = true;
    s.occlusion_forced = true;
    s.last_update_time = -1.0;
    s.frame_accumulator = 0.0;
    push_listener();
    push_globals(true);
    streams_restart();
    start_output();
    return {};
}

void audio_set_focused(bool focused) {
    if (g_state.focused == focused) return;
    g_state.focused = focused;
    g_state.globals_dirty = true;
}

void audio_set_occlusion_fn(AudioOcclusionFn fn, void* user) {
    g_state.occlusion_fn = fn;
    g_state.occlusion_user = user;
    g_state.occlusion_forced = true;
}

void audio_request_occlusion_update() { g_state.occlusion_forced = true; }

AudioListener audio_listener_from_angles(Vec3 position, const Angles& angles) {
    AudioListener l;
    l.position = position;
    angle_vectors(angles, &l.forward, &l.right, &l.up);
    return l;
}

void audio_update(const AudioListener& listener) {
    AudioState& s = g_state;
    if (!s.initialized) return;
    const f64 now = time_seconds();

    // Listener (basis re-normalised; non-finite input keeps the last frame).
    if (is_finite(listener.position) && is_finite(listener.forward) && is_finite(listener.right) &&
        is_finite(listener.up)) {
        s.listener.position = listener.position;
        s.listener.forward = normalize_or(listener.forward, Vec3(1.0f, 0.0f, 0.0f));
        s.listener.right = normalize_or(listener.right, Vec3(0.0f, -1.0f, 0.0f));
        s.listener.up = normalize_or(listener.up, Vec3(0.0f, 0.0f, 1.0f));
        s.listener.velocity = listener.velocity;
        s.listener_dirty = true;
    }

    const u32 n = s.mixer->voice_count();
    for (u32 slot = 0; slot < n; ++slot) reconcile(slot);
    run_occlusion(now);
    flush_pending();
    streams_refill();

    if (s.realtime_null) {
        advance_null_clock(now);
    } else {
        watchdog(now);
    }
}

bool audio_mix_offline(f32* out_interleaved, u32 frames) {
    AudioState& s = g_state;
    if (!s.initialized || s.device_running || !out_interleaved) return false;
    u32 done = 0;
    while (done < frames) {
        const u32 n = (frames - done) < kOfflineChunkFrames ? (frames - done) : kOfflineChunkFrames;
        streams_refill();
        s.mixer->render(out_interleaved + static_cast<usize>(done) * 2u, n);
        done += n;
    }
    return true;
}

AudioStats audio_stats() {
    AudioStats st;
    const AudioState& s = g_state;
    if (!s.initialized) return st;
    const Mixer& m = *s.mixer;
    st.device = s.device_running;
    st.sample_rate = s.config.sample_rate;
    st.voice_capacity = m.voice_count();
    for (u32 slot = 0; slot < m.voice_count(); ++slot) {
        const VoiceRecord& rec = s.records[slot];
        if (rec.active && m.finished_generation(slot) != rec.generation) ++st.voices_active;
    }
    st.mixer_voices = m.stats().voices.load(std::memory_order_relaxed);
    st.mixer_voices_audible = m.stats().voices_audible.load(std::memory_order_relaxed);
    st.sound_count = static_cast<u32>(s.sounds.size());
    for (const SoundData& sd : s.sounds) st.sound_bytes += sd.info.bytes;
    st.plays = s.plays;
    st.steals = s.steals;
    st.dropped = s.dropped;
    st.queue_full = s.queue_full;
    st.tail_overflows = m.stats().tail_overflows.load(std::memory_order_relaxed);
    st.stream_underruns = m.stats().stream_underruns.load(std::memory_order_relaxed);
    st.callbacks = m.stats().callbacks.load(std::memory_order_relaxed);
    st.last_callback_frames = m.stats().last_frames.load(std::memory_order_relaxed);
    st.mix_ms_last = static_cast<f32>(static_cast<f64>(m.stats().mix_ns_last.load(std::memory_order_relaxed)) * 1e-6);
    st.mix_ms_max = static_cast<f32>(static_cast<f64>(m.stats().mix_ns_max.load(std::memory_order_relaxed)) * 1e-6);
    if (st.callbacks > 0) {
        st.mix_ms_avg = static_cast<f32>(static_cast<f64>(m.stats().mix_ns_total.load(std::memory_order_relaxed)) * 1e-6 /
                                         static_cast<f64>(st.callbacks));
    }
    return st;
}

// ---------------------------------------------------------------------------
// Playback API
// ---------------------------------------------------------------------------

VoiceHandle sound_play(SoundDefId def_id, const PlayParams& params) {
    if (!g_state.initialized) return VoiceHandle{};
    const SoundDef* def = sound_def_get(def_id);
    if (!def) return VoiceHandle{};
    const SoundData* data = sound_data(def->sound);
    if (!data) {
        // Not precached (or the file failed to load): warn once per definition.
        static constexpr u32 kWarnBits = kAudioMaxSoundDefs;
        static u64 warned[kWarnBits / 64] = {};
        const u32 index = def_id.value - 1;
        if (index < kWarnBits && !(warned[index / 64] & (1ull << (index % 64)))) {
            warned[index / 64] |= 1ull << (index % 64);
            log_warn("audio: sound '%s' is not loaded (missing file or not precached)", def->name.c_str());
        }
        ++g_state.dropped;
        return VoiceHandle{};
    }
    return play(*data, def, params);
}

VoiceHandle sound_play(SoundId sound, const PlayParams& params) {
    if (!g_state.initialized) return VoiceHandle{};
    const SoundData* data = sound_data(sound);
    if (!data) return VoiceHandle{};
    return play(*data, nullptr, params);
}

void sound_stop(VoiceHandle handle) {
    u32 slot = 0;
    VoiceRecord* rec = active_record(handle, &slot);
    if (!rec) return;
    rec->active = false;
    rec->params_dirty = false;
    post_stop(slot, *rec);
}

void sound_set_position(VoiceHandle handle, Vec3 position) {
    if (!is_finite(position)) return;
    VoiceRecord* rec = active_record(handle);
    if (!rec || !rec->positional) return;
    rec->position = position;
    update_params(handle, kCmdSetPosition);
}

void sound_set_volume(VoiceHandle handle, f32 volume) {
    VoiceRecord* rec = active_record(handle);
    if (!rec) return;
    rec->volume = sanitize(volume, 0.0f, 16.0f, 1.0f) * rec->def_volume;
    update_params(handle, kCmdSetVolume);
}

void sound_set_pitch(VoiceHandle handle, f32 pitch) {
    VoiceRecord* rec = active_record(handle);
    if (!rec) return;
    rec->pitch = sanitize(pitch, kAudioMinPitch, kAudioMaxPitch, 1.0f);
    update_params(handle, kCmdSetPitch);
}

bool sound_is_playing(VoiceHandle handle) { return active_record(handle) != nullptr; }

f32 sound_effective_gain(VoiceHandle handle) {
    u32 slot = 0;
    if (!active_record(handle, &slot)) return 0.0f;
    return g_state.mixer->voice_gain(slot);
}

void sound_stop_all() {
    AudioState& s = g_state;
    if (!s.initialized) return;
    for (VoiceRecord& rec : s.records) {
        rec.active = false;
        rec.params_dirty = false;
        rec.stop_pending = false;
    }
    Command c;
    c.type = Cmd::StopAll;
    s.stop_all_pending = !post_command(c);
}

void sound_stop_entity(u32 entity) {
    AudioState& s = g_state;
    if (!s.initialized || entity == 0) return;
    const u32 n = s.mixer->voice_count();
    for (u32 slot = 0; slot < n; ++slot) {
        reconcile(slot);
        VoiceRecord& rec = s.records[slot];
        if (!rec.active || rec.entity != entity) continue;
        rec.active = false;
        rec.params_dirty = false;
        post_stop(slot, rec);
    }
}

void sound_unload_all() {
    AudioState& s = g_state;
    if (!s.initialized) return;
    Command c;
    c.type = Cmd::StopAll;
    c.flags = kCmdImmediate;
    if (!post_blocking(c)) {
        // Device wedged: closing it guarantees the callback no longer runs.
        log_warn("audio: could not reach the mixer; closing the device before unloading sounds");
        close_device();
        s.config.null_device = true;
        s.realtime_null = true;
        s.mixer->process_commands();
        s.mixer->post(c);
    }
    sync_mixer();
    for (VoiceRecord& rec : s.records) {
        rec.active = false;
        rec.params_dirty = false;
        rec.stop_pending = false;
    }
    s.stop_all_pending = false;
    sounds_free_all();
}

}  // namespace grim
