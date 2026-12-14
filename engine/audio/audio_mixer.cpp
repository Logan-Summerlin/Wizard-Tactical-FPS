// The mixer: runs in the device callback on the audio thread (or on the main
// thread for null devices). Real-time rules: no locks, no logging, no
// allocation, bounded work per callback.
//
// Per callback: apply queued commands, then render in blocks of 64 frames.
// Per block and voice: evaluate spatial targets (distance, pan, rear and
// occlusion filters), smooth occlusion/rear with slew limits, ramp the
// channel gains linearly across the block (no zipper noise), fetch the
// source with linear-interpolation resampling (32.32 fixed-point cursor),
// filter and accumulate into the sfx bus. Streams feed the music and sfx
// buses from their rings. The buses are scaled by their ramped volumes, the
// master bus by the master volume, and a peak limiter + soft clipper keep
// the output within [-1, 1].
#include <cmath>
#include <cstring>

#include "engine/audio/audio_internal.h"
#include "engine/core/time.h"

namespace grim::audio_detail {

namespace {

constexpr f64 kFixedOne = 4294967296.0;  // 2^32
constexpr f32 kS16Scale = 1.0f / 32768.0f;
constexpr f32 kFracScale = 1.0f / 4294967296.0f;
constexpr f32 kDenormal = 1e-18f;
constexpr u32 kRingMask = kAudioStreamRingFrames - 1;
static_assert((kAudioStreamRingFrames & kRingMask) == 0, "stream ring must be a power of two");

inline f32 clamp01(f32 v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// Moves `current` toward `target` by at most `max_step`.
inline f32 slew(f32 current, f32 target, f32 max_step) {
    const f32 d = target - current;
    if (d > max_step) return current + max_step;
    if (d < -max_step) return current - max_step;
    return target;
}

inline u64 pitch_to_step(f32 pitch) {
    if (!(pitch == pitch)) pitch = 1.0f;
    pitch = pitch < kAudioMinPitch ? kAudioMinPitch : (pitch > kAudioMaxPitch ? kAudioMaxPitch : pitch);
    return static_cast<u64>(static_cast<f64>(pitch) * kFixedOne + 0.5);
}

inline f32 flush_denormal(f32 v) { return (v < kDenormal && v > -kDenormal) ? 0.0f : v; }

inline f32 soft_clip(f32 x) {
    constexpr f32 t = kLimiterThreshold;
    const f32 a = x < 0.0f ? -x : x;
    if (a <= t) return x;
    const f32 y = t + (1.0f - t) * std::tanh((a - t) / (1.0f - t));
    return x < 0.0f ? -y : y;
}

inline f32 fade_rate(f32 seconds, f32 sample_rate) {
    const f32 frames = seconds * sample_rate;
    return frames >= 1.0f ? 1.0f / frames : 1.0f;
}

}  // namespace

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void Mixer::init(u32 sample_rate, u32 voice_count, StreamRing* rings) {
    sample_rate_ = sample_rate > 0 ? sample_rate : 48000;
    voice_count_ = voice_count < 1 ? 1 : (voice_count > kAudioMaxVoices ? kAudioMaxVoices : voice_count);
    rings_ = rings;
    for (MixVoice& v : voices_) v = MixVoice();
    for (MixVoice& v : tails_) v = MixVoice();
    for (MixStream& st : streams_) st = MixStream();
    queue_.reset();
    listener_ = AudioListener();

    const f32 fs = static_cast<f32>(sample_rate_);
    start_env_rate_ = fade_rate(kStartFadeSeconds, fs);
    stop_env_rate_ = fade_rate(kStopFadeSeconds, fs);
    occlusion_step_ = 1.0f / (kOcclusionSmoothSeconds * fs);
    rear_step_ = 1.0f / (kRearSmoothSeconds * fs);
    bus_step_ = 1.0f / (kBusSmoothSeconds * fs);
    rear_coef_ = one_pole_coefficient(kRearCutoffHz, fs);
    // Two identical cascaded one-poles are -3 dB at fc_pole * sqrt(sqrt(2) - 1);
    // raise each pole by 1/0.6436 so the pair is -3 dB at kOcclusionCutoffHz.
    occlusion_coef_ = one_pole_coefficient(kOcclusionCutoffHz * 1.5537740f, fs);
    limiter_attack_ = 1.0f - std::exp(-1.0f / (kLimiterAttackSeconds * fs));
    limiter_release_ = std::exp(-1.0f / (kLimiterReleaseSeconds * fs));
    limiter_env_ = 0.0f;
    master_ = master_target_ = 1.0f;
    sfx_ = sfx_target_ = 1.0f;
    music_ = music_target_ = 1.0f;
    globals_received_ = false;

    for (u32 i = 0; i < kAudioMaxVoices; ++i) {
        finished_gen_[i].store(0, std::memory_order_relaxed);
        published_gain_[i].store(0.0f, std::memory_order_relaxed);
    }
    for (u32 i = 0; i < kStreamCount; ++i) stream_idle_gen_[i].store(0, std::memory_order_relaxed);
    fence_ack_.store(0, std::memory_order_relaxed);
    stats_.callbacks.store(0, std::memory_order_relaxed);
    stats_.tail_overflows.store(0, std::memory_order_relaxed);
    stats_.stream_underruns.store(0, std::memory_order_relaxed);
    stats_.mix_ns_total.store(0, std::memory_order_relaxed);
    stats_.mix_ns_last.store(0, std::memory_order_relaxed);
    stats_.mix_ns_max.store(0, std::memory_order_relaxed);
    stats_.last_frames.store(0, std::memory_order_relaxed);
    stats_.voices.store(0, std::memory_order_relaxed);
    stats_.voices_audible.store(0, std::memory_order_relaxed);
    // No fence needed: init runs only while no audio thread exists (before
    // ma_device_start or after ma_device_uninit), and starting the device
    // thread orders these writes before the first callback.
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void Mixer::process_commands() {
    // Bounded so a producer that keeps pushing cannot stall the callback.
    Command cmd;
    for (u32 i = 0; i < kAudioCommandQueueCapacity * 2; ++i) {
        if (!queue_.pop(&cmd)) break;
        apply(cmd);
    }
}

void Mixer::release_voice(MixVoice& v, i32 slot) {
    v.state = VoiceState::Free;
    v.pcm = nullptr;
    v.effective = 0.0f;
    if (slot >= 0) {
        published_gain_[slot].store(0.0f, std::memory_order_relaxed);
        finished_gen_[slot].store(v.generation, std::memory_order_release);
    }
}

void Mixer::move_to_tail(MixVoice& v) {
    // Nothing audible yet (started and replaced before any output): drop it.
    if (v.env <= 0.0f && v.gain_l == 0.0f && v.gain_r == 0.0f) return;
    MixVoice* tail = nullptr;
    for (MixVoice& t : tails_) {
        if (t.state == VoiceState::Free) {
            tail = &t;
            break;
        }
    }
    if (!tail) {
        // All tails busy: cut the most faded one.
        tail = &tails_[0];
        for (MixVoice& t : tails_) {
            if (t.env < tail->env) tail = &t;
        }
        stats_.tail_overflows.fetch_add(1, std::memory_order_relaxed);
    }
    *tail = v;
    tail->state = VoiceState::Stopping;
    tail->env_rate = -stop_env_rate_;
}

void Mixer::start_voice(const Command& cmd) {
    MixVoice& v = voices_[cmd.slot];
    if (v.state != VoiceState::Free) move_to_tail(v);
    v = MixVoice();
    v.generation = cmd.generation;
    if (!cmd.pcm || cmd.frames == 0 || (cmd.channels != 1 && cmd.channels != 2)) {
        release_voice(v, cmd.slot);  // malformed: report it finished immediately
        return;
    }
    v.pcm = cmd.pcm;
    v.frames = cmd.frames;
    v.channels = cmd.channels;
    v.loop = (cmd.flags & kCmdLoop) != 0;
    v.positional = (cmd.flags & kCmdPositional) != 0;
    v.sound_class = cmd.sound_class < static_cast<u8>(SoundClass::Count) ? static_cast<SoundClass>(cmd.sound_class)
                                                                         : SoundClass::World;
    v.step = pitch_to_step(cmd.pitch);
    v.position = cmd.position;
    v.radius = cmd.radius;
    v.volume = cmd.volume;
    v.occlusion_target = clamp01(cmd.occlusion);
    v.occlusion = v.occlusion_target;  // the first trace ran at sound_play: start at its value
    if (v.positional) v.rear = sound_spatialize(listener_, v.position, v.radius, v.sound_class).behind;
    v.env = 0.0f;
    v.env_rate = start_env_rate_;
    v.state = VoiceState::Playing;
    published_gain_[cmd.slot].store(0.0f, std::memory_order_relaxed);
}

void Mixer::apply(const Command& cmd) {
    switch (cmd.type) {
        case Cmd::Play:
            if (cmd.slot < voice_count_) start_voice(cmd);
            break;
        case Cmd::Stop: {
            if (cmd.slot >= voice_count_) break;
            MixVoice& v = voices_[cmd.slot];
            if (v.state == VoiceState::Free || v.generation != cmd.generation) break;
            if (cmd.flags & kCmdImmediate) {
                release_voice(v, cmd.slot);
            } else if (v.state == VoiceState::Playing) {
                v.state = VoiceState::Stopping;
                v.env_rate = -stop_env_rate_;
            }
            break;
        }
        case Cmd::Params: {
            if (cmd.slot >= voice_count_) break;
            MixVoice& v = voices_[cmd.slot];
            if (v.state == VoiceState::Free || v.generation != cmd.generation) break;
            if (cmd.flags & kCmdSetPosition) v.position = cmd.position;
            if (cmd.flags & kCmdSetVolume) v.volume = cmd.volume;
            if (cmd.flags & kCmdSetPitch) v.step = pitch_to_step(cmd.pitch);
            if (cmd.flags & kCmdSetOcclusion) v.occlusion_target = clamp01(cmd.occlusion);
            break;
        }
        case Cmd::Listener:
            listener_.position = cmd.position;
            listener_.forward = cmd.forward;
            listener_.right = cmd.right;
            listener_.up = cmd.up;
            break;
        case Cmd::Globals:
            master_target_ = clamp01(cmd.volume);
            sfx_target_ = clamp01(cmd.pitch);
            music_target_ = clamp01(cmd.radius);
            if (!globals_received_) {  // the first values apply instantly (nothing plays yet)
                master_ = master_target_;
                sfx_ = sfx_target_;
                music_ = music_target_;
                globals_received_ = true;
            }
            break;
        case Cmd::StopAll: {
            const bool immediate = (cmd.flags & kCmdImmediate) != 0;
            for (u32 i = 0; i < voice_count_; ++i) {
                MixVoice& v = voices_[i];
                if (v.state == VoiceState::Free) continue;
                if (immediate) {
                    release_voice(v, static_cast<i32>(i));
                } else if (v.state == VoiceState::Playing) {
                    v.state = VoiceState::Stopping;
                    v.env_rate = -stop_env_rate_;
                }
            }
            if (immediate) {
                for (MixVoice& t : tails_) release_voice(t, -1);
            }
            break;
        }
        case Cmd::StreamStart: {
            if (cmd.slot >= kStreamCount || !rings_) break;
            MixStream& st = streams_[cmd.slot];
            st.generation = cmd.generation;
            st.volume = cmd.volume;
            if (st.state == StreamState::Idle) {
                StreamRing& ring = rings_[cmd.slot];
                const u64 r = ring.read_pos.load(std::memory_order_relaxed);
                if (cmd.stream_pos > r) ring.read_pos.store(cmd.stream_pos, std::memory_order_release);
                st.state = StreamState::Playing;
                st.env = 0.0f;
                st.gain = 0.0f;
                st.env_rate = fade_rate(cmd.fade, static_cast<f32>(sample_rate_));
            } else {
                // Fade the current track out, then jump to the new one.
                st.state = StreamState::Switching;
                st.pending_start = cmd.stream_pos;
                st.pending_fade = cmd.fade;
                st.env_rate = -fade_rate(kStreamSwitchFadeSeconds, static_cast<f32>(sample_rate_));
            }
            break;
        }
        case Cmd::StreamStop: {
            if (cmd.slot >= kStreamCount) break;
            MixStream& st = streams_[cmd.slot];
            if (st.state == StreamState::Idle) break;
            st.state = StreamState::Stopping;
            st.env_rate = -fade_rate(cmd.fade, static_cast<f32>(sample_rate_));
            break;
        }
        case Cmd::StreamVolume:
            if (cmd.slot < kStreamCount) streams_[cmd.slot].volume = cmd.volume;
            break;
        case Cmd::Fence:
            fence_ack_.store(cmd.generation, std::memory_order_release);
            break;
        case Cmd::None:
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// Voices
// ---------------------------------------------------------------------------

// Resamples up to n frames of the voice into dst (mono: n floats, stereo: 2n
// interleaved). Returns the frames produced; fewer than n when a one-shot
// reached its end (the rest of dst is zeroed).
u32 Mixer::fetch(MixVoice& v, f32* dst, u32 n) {
    const u64 end = static_cast<u64>(v.frames) << 32;
    const i16* pcm = v.pcm;
    const u32 frames = v.frames;
    for (u32 i = 0; i < n; ++i) {
        if (v.cursor >= end) {
            if (!v.loop) {
                std::memset(dst + static_cast<usize>(i) * v.channels, 0,
                            sizeof(f32) * static_cast<usize>(n - i) * v.channels);
                return i;
            }
            v.cursor %= end;
        }
        const u32 idx = static_cast<u32>(v.cursor >> 32);
        const f32 frac = static_cast<f32>(static_cast<u32>(v.cursor)) * kFracScale;
        u32 next = idx + 1;
        bool has_next = next < frames;
        if (!has_next && v.loop) {
            next = 0;
            has_next = true;
        }
        if (v.channels == 1) {
            const f32 s0 = static_cast<f32>(pcm[idx]);
            const f32 s1 = has_next ? static_cast<f32>(pcm[next]) : 0.0f;
            dst[i] = (s0 + (s1 - s0) * frac) * kS16Scale;
        } else {
            const f32 l0 = static_cast<f32>(pcm[idx * 2u]);
            const f32 r0 = static_cast<f32>(pcm[idx * 2u + 1u]);
            const f32 l1 = has_next ? static_cast<f32>(pcm[next * 2u]) : 0.0f;
            const f32 r1 = has_next ? static_cast<f32>(pcm[next * 2u + 1u]) : 0.0f;
            dst[i * 2u] = (l0 + (l1 - l0) * frac) * kS16Scale;
            dst[i * 2u + 1u] = (r0 + (r1 - r0) * frac) * kS16Scale;
        }
        v.cursor += v.step;
    }
    return n;
}

bool Mixer::mix_voice(MixVoice& v, f32* acc, u32 n, bool* audible) {
    *audible = false;
    // 1. Targets for the end of this block.
    f32 env_end = v.env + v.env_rate * static_cast<f32>(n);
    env_end = clamp01(env_end);
    f32 target_l, target_r;
    f32 a_rear = 1.0f, a_occ = 1.0f;
    if (v.positional) {
        const SpatialResult sp = sound_spatialize(listener_, v.position, v.radius, v.sound_class);
        v.occlusion = slew(v.occlusion, v.occlusion_target, occlusion_step_ * static_cast<f32>(n));
        v.rear = slew(v.rear, sp.behind, rear_step_ * static_cast<f32>(n));
        const f32 g = v.volume * sp.distance_gain * sound_occlusion_gain(v.occlusion);
        v.effective = env_end * g;
        target_l = v.effective * sp.pan_left;
        target_r = v.effective * sp.pan_right;
        a_rear = 1.0f + (rear_coef_ - 1.0f) * v.rear;
        a_occ = 1.0f + (occlusion_coef_ - 1.0f) * v.occlusion;
    } else {
        v.effective = env_end * v.volume;
        const f32 c = v.channels == 1 ? kCenterGain : 1.0f;
        target_l = target_r = v.effective * c;
    }

    // 2. Render (or skip when inaudible for the whole block: a "virtual" voice).
    const f32 peak = std::fabs(v.gain_l) + std::fabs(v.gain_r) + std::fabs(target_l) + std::fabs(target_r);
    u32 produced = n;
    if (peak < kInaudibleGain) {
        const u64 end = static_cast<u64>(v.frames) << 32;
        const u64 advance = v.step * n;
        if (end - (v.cursor < end ? v.cursor : end) <= advance && !v.loop) {
            produced = 0;  // reached the end during this block
        }
        v.cursor += advance;
        if (v.loop && end > 0) v.cursor %= end;
        v.lp_rear = v.lp_occ1 = v.lp_occ2 = 0.0f;
    } else {
        *audible = true;
        f32* src = fetch_buf_;
        produced = fetch(v, src, n);
        const f32 inv_n = 1.0f / static_cast<f32>(n);
        const f32 dl = (target_l - v.gain_l) * inv_n;
        const f32 dr = (target_r - v.gain_r) * inv_n;
        f32 gl = v.gain_l;
        f32 gr = v.gain_r;
        if (v.positional) {
            const bool stereo = v.channels == 2;
            if (a_rear >= 1.0f && a_occ >= 1.0f) {
                f32 x = 0.0f;
                for (u32 i = 0; i < n; ++i) {
                    x = stereo ? (src[i * 2u] + src[i * 2u + 1u]) * 0.5f : src[i];
                    gl += dl;
                    gr += dr;
                    acc[i * 2u] += x * gl;
                    acc[i * 2u + 1u] += x * gr;
                }
                v.lp_rear = v.lp_occ1 = v.lp_occ2 = x;  // filters stay in step with the signal
            } else {
                f32 y_rear = v.lp_rear, y1 = v.lp_occ1, y2 = v.lp_occ2;
                for (u32 i = 0; i < n; ++i) {
                    const f32 x = stereo ? (src[i * 2u] + src[i * 2u + 1u]) * 0.5f : src[i];
                    y_rear += a_rear * (x - y_rear);
                    y1 += a_occ * (y_rear - y1);
                    y2 += a_occ * (y1 - y2);
                    gl += dl;
                    gr += dr;
                    acc[i * 2u] += y2 * gl;
                    acc[i * 2u + 1u] += y2 * gr;
                }
                v.lp_rear = flush_denormal(y_rear);
                v.lp_occ1 = flush_denormal(y1);
                v.lp_occ2 = flush_denormal(y2);
            }
        } else if (v.channels == 1) {
            for (u32 i = 0; i < n; ++i) {
                gl += dl;
                gr += dr;
                acc[i * 2u] += src[i] * gl;
                acc[i * 2u + 1u] += src[i] * gr;
            }
        } else {
            for (u32 i = 0; i < n; ++i) {
                gl += dl;
                gr += dr;
                acc[i * 2u] += src[i * 2u] * gl;
                acc[i * 2u + 1u] += src[i * 2u + 1u] * gr;
            }
        }
    }
    v.gain_l = target_l;
    v.gain_r = target_r;
    v.env = env_end;
    if (v.env_rate > 0.0f && env_end >= 1.0f) v.env_rate = 0.0f;
    if (produced < n) return false;                        // one-shot ended
    if (v.env_rate < 0.0f && env_end <= 0.0f) return false;  // fade-out complete
    return true;
}

// ---------------------------------------------------------------------------
// Streams
// ---------------------------------------------------------------------------

void Mixer::stream_finish_stop(u32 index) {
    MixStream& st = streams_[index];
    if (st.state == StreamState::Switching && rings_) {
        StreamRing& ring = rings_[index];
        const u64 r = ring.read_pos.load(std::memory_order_relaxed);
        if (st.pending_start > r) ring.read_pos.store(st.pending_start, std::memory_order_release);
        st.state = StreamState::Playing;
        st.env = 0.0f;
        st.gain = 0.0f;
        st.env_rate = fade_rate(st.pending_fade, static_cast<f32>(sample_rate_));
        return;
    }
    st.state = StreamState::Idle;
    st.env = 0.0f;
    st.gain = 0.0f;
    st.env_rate = 0.0f;
    stream_idle_gen_[index].store(st.generation, std::memory_order_release);
}

void Mixer::mix_stream(u32 index, f32* acc, u32 n) {
    MixStream& st = streams_[index];
    if (st.state == StreamState::Idle || !rings_) return;
    StreamRing& ring = rings_[index];
    u64 r = ring.read_pos.load(std::memory_order_relaxed);
    const u64 w = ring.write_pos.load(std::memory_order_acquire);
    u64 avail = w >= r ? w - r : 0;
    if (avail > kAudioStreamRingFrames) avail = kAudioStreamRingFrames;
    const u32 take = avail < n ? static_cast<u32>(avail) : n;

    const f32 env_end = clamp01(st.env + st.env_rate * static_cast<f32>(n));
    const f32 target = st.volume * env_end;
    const f32 d = (target - st.gain) / static_cast<f32>(n);
    f32 g = st.gain;
    const f32* samples = ring.samples;
    for (u32 i = 0; i < take; ++i) {
        const u32 idx = static_cast<u32>((r + i) & kRingMask);
        g += d;
        acc[i * 2u] += samples[idx * 2u] * g;
        acc[i * 2u + 1u] += samples[idx * 2u + 1u] * g;
    }
    r += take;
    ring.read_pos.store(r, std::memory_order_release);
    st.gain = target;
    st.env = env_end;
    if (st.env_rate > 0.0f && env_end >= 1.0f) st.env_rate = 0.0f;

    if (take < n && st.state != StreamState::Switching) {
        const u64 end = ring.end_pos.load(std::memory_order_acquire);
        if (r >= end) {
            st.state = StreamState::Stopping;  // finished: go idle below
            st.env_rate = -1.0f;
            st.env = 0.0f;
        } else if (st.state == StreamState::Playing) {
            stats_.stream_underruns.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (st.env_rate < 0.0f && st.env <= 0.0f) stream_finish_stop(index);
}

// ---------------------------------------------------------------------------
// Render
// ---------------------------------------------------------------------------

void Mixer::render(f32* out, u32 frames) {
    const u64 t0 = time_nanoseconds();
    process_commands();

    u32 voices_seen = 0, voices_audible = 0;
    u32 done = 0;
    while (done < frames) {
        const u32 n = (frames - done) < kMixBlockFrames ? (frames - done) : kMixBlockFrames;
        std::memset(sfx_bus_, 0, sizeof(f32) * n * 2u);
        std::memset(music_bus_, 0, sizeof(f32) * n * 2u);
        voices_seen = voices_audible = 0;

        for (u32 slot = 0; slot < voice_count_; ++slot) {
            MixVoice& v = voices_[slot];
            if (v.state == VoiceState::Free) continue;
            bool audible = false;
            ++voices_seen;
            if (!mix_voice(v, sfx_bus_, n, &audible)) release_voice(v, static_cast<i32>(slot));
            if (audible) ++voices_audible;
        }
        for (MixVoice& t : tails_) {
            if (t.state == VoiceState::Free) continue;
            bool audible = false;
            ++voices_seen;
            if (!mix_voice(t, sfx_bus_, n, &audible)) release_voice(t, -1);
            if (audible) ++voices_audible;
        }
        mix_stream(kStreamMusic, music_bus_, n);
        mix_stream(kStreamAmbience, sfx_bus_, n);

        // Buses: linear ramps toward the slewed targets, then the limiter.
        const f32 nf = static_cast<f32>(n);
        const f32 sfx_end = slew(sfx_, sfx_target_, bus_step_ * nf);
        const f32 music_end = slew(music_, music_target_, bus_step_ * nf);
        const f32 master_end = slew(master_, master_target_, bus_step_ * nf);
        const f32 d_sfx = (sfx_end - sfx_) / nf;
        const f32 d_music = (music_end - music_) / nf;
        const f32 d_master = (master_end - master_) / nf;
        f32 g_sfx = sfx_, g_music = music_, g_master = master_;
        f32 env = limiter_env_;
        f32* o = out + static_cast<usize>(done) * 2u;
        for (u32 i = 0; i < n; ++i) {
            g_sfx += d_sfx;
            g_music += d_music;
            g_master += d_master;
            f32 l = (sfx_bus_[i * 2u] * g_sfx + music_bus_[i * 2u] * g_music) * g_master;
            f32 r = (sfx_bus_[i * 2u + 1u] * g_sfx + music_bus_[i * 2u + 1u] * g_music) * g_master;
            const f32 al = std::fabs(l), ar = std::fabs(r);
            const f32 p = al > ar ? al : ar;
            env = p > env ? env + (p - env) * limiter_attack_ : p + (env - p) * limiter_release_;
            if (env > kLimiterThreshold) {
                const f32 g = kLimiterThreshold / env;
                l *= g;
                r *= g;
            }
            o[i * 2u] = soft_clip(l);
            o[i * 2u + 1u] = soft_clip(r);
        }
        limiter_env_ = flush_denormal(env);
        sfx_ = sfx_end;
        music_ = music_end;
        master_ = master_end;
        done += n;
    }

    for (u32 slot = 0; slot < voice_count_; ++slot) {
        const MixVoice& v = voices_[slot];
        published_gain_[slot].store(v.state == VoiceState::Free ? 0.0f : v.effective, std::memory_order_relaxed);
    }
    const u64 dt = time_nanoseconds() - t0;
    stats_.callbacks.fetch_add(1, std::memory_order_relaxed);
    stats_.mix_ns_total.fetch_add(dt, std::memory_order_relaxed);
    stats_.mix_ns_last.store(dt, std::memory_order_relaxed);
    if (dt > stats_.mix_ns_max.load(std::memory_order_relaxed)) stats_.mix_ns_max.store(dt, std::memory_order_relaxed);
    stats_.last_frames.store(frames, std::memory_order_relaxed);
    stats_.voices.store(voices_seen, std::memory_order_relaxed);
    stats_.voices_audible.store(voices_audible, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Silent advance (null realtime device)
// ---------------------------------------------------------------------------

void Mixer::advance_voice_silent(MixVoice& v, u32 n, i32 slot) {
    if (v.state == VoiceState::Stopping) {  // fades complete instantly
        release_voice(v, slot);
        return;
    }
    v.env = 1.0f;
    v.env_rate = 0.0f;
    v.occlusion = v.occlusion_target;
    f32 g = v.volume;
    if (v.positional) {
        const SpatialResult sp = sound_spatialize(listener_, v.position, v.radius, v.sound_class);
        v.rear = sp.behind;
        g *= sp.distance_gain * sound_occlusion_gain(v.occlusion);
    }
    v.effective = g;
    const u64 end = static_cast<u64>(v.frames) << 32;
    const u64 advance = v.step * n;  // step <= 2^35, n <= 2^24: no overflow
    if (!v.loop && (v.cursor >= end || end - v.cursor <= advance)) {
        release_voice(v, slot);
        return;
    }
    v.cursor += advance;
    if (v.loop && end > 0) v.cursor %= end;
    if (slot >= 0) published_gain_[slot].store(v.effective, std::memory_order_relaxed);
}

void Mixer::advance_stream_silent(u32 index, u32 n) {
    MixStream& st = streams_[index];
    if (st.state == StreamState::Idle || !rings_) return;
    StreamRing& ring = rings_[index];
    if (st.state == StreamState::Stopping || st.state == StreamState::Switching) {
        st.env = 0.0f;
        stream_finish_stop(index);
        if (st.state == StreamState::Idle) return;
    }
    st.env = 1.0f;
    st.env_rate = 0.0f;
    st.gain = st.volume;
    const u64 r = ring.read_pos.load(std::memory_order_relaxed);
    const u64 w = ring.write_pos.load(std::memory_order_acquire);
    const u64 avail = w >= r ? w - r : 0;
    const u64 take = avail < n ? avail : n;
    ring.read_pos.store(r + take, std::memory_order_release);
    if (take < n && r + take >= ring.end_pos.load(std::memory_order_acquire)) stream_finish_stop(index);
}

void Mixer::advance_silent(u32 frames) {
    const u64 t0 = time_nanoseconds();
    process_commands();
    if (frames > (1u << 24)) frames = 1u << 24;
    for (u32 slot = 0; slot < voice_count_; ++slot) {
        MixVoice& v = voices_[slot];
        if (v.state != VoiceState::Free) advance_voice_silent(v, frames, static_cast<i32>(slot));
    }
    for (MixVoice& t : tails_) {
        if (t.state != VoiceState::Free) release_voice(t, -1);
    }
    for (u32 i = 0; i < kStreamCount; ++i) advance_stream_silent(i, frames);
    master_ = master_target_;
    sfx_ = sfx_target_;
    music_ = music_target_;
    const u64 dt = time_nanoseconds() - t0;
    stats_.callbacks.fetch_add(1, std::memory_order_relaxed);
    stats_.mix_ns_total.fetch_add(dt, std::memory_order_relaxed);
    stats_.mix_ns_last.store(dt, std::memory_order_relaxed);
    stats_.last_frames.store(frames, std::memory_order_relaxed);
}

}  // namespace grim::audio_detail
