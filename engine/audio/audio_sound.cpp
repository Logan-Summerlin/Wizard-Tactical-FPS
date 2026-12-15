// Sound assets: decoding through miniaudio, the path-keyed cache and the
// sounds.gdf definitions (load-time code: std-free, but allowed to allocate).
#include <cmath>
#include <cstdint>
#include <cstring>

#include "engine/audio/audio_internal.h"
#include "engine/audio/audio_ma.h"
#include "engine/core/gdf.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"

namespace grim {

const char* sound_class_name(SoundClass cls) {
    switch (cls) {
        case SoundClass::World: return "world";
        case SoundClass::Footstep: return "footstep";
        case SoundClass::Spell: return "spell";
        case SoundClass::Voice: return "voice";
        case SoundClass::Ui: return "ui";
        case SoundClass::Objective: return "objective";
        default: return "?";
    }
}

namespace audio_detail {

// ---------------------------------------------------------------------------
// miniaudio allocation callbacks
// ---------------------------------------------------------------------------

namespace {

// The tag travels in pUserData as (tag + 1) so no storage is needed.
MemTag tag_from_user(void* user) {
    const std::uintptr_t v = reinterpret_cast<std::uintptr_t>(user);
    return v >= 1 && v <= kMemTagCount ? static_cast<MemTag>(v - 1) : MemTag::Temp;
}
void* ma_on_malloc(size_t size, void* user) { return mem_alloc(size, kMemMinAlign, tag_from_user(user)); }
void* ma_on_realloc(void* ptr, size_t size, void* user) {
    return mem_realloc(ptr, size, kMemMinAlign, tag_from_user(user));
}
void ma_on_free(void* ptr, void* user) {
    GRIM_UNUSED(user);
    mem_free(ptr);
}

}  // namespace

ma_allocation_callbacks ma_callbacks(MemTag tag) {
    ma_allocation_callbacks cb;
    cb.pUserData = reinterpret_cast<void*>(static_cast<std::uintptr_t>(tag) + 1);
    cb.onMalloc = &ma_on_malloc;
    cb.onRealloc = &ma_on_realloc;
    cb.onFree = &ma_on_free;
    return cb;
}

// ---------------------------------------------------------------------------
// Decoding
// ---------------------------------------------------------------------------

namespace {

constexpr u32 kDecodeChunkFrames = 2048;
constexpr u32 kMaxSourceChannels = 32;  // anything above is a corrupt header

struct Decoded {
    Array<i16> pcm{MemTag::Temp};
    u32 frames = 0;
    u32 channels = 0;
    u32 source_rate = 0;
    u32 source_channels = 0;
};

// f32 [-1, 1] -> s16 with the inverse of miniaudio's s16 -> f32 scale
// (1/32768), so 16-bit sources at the device rate round-trip bit-exactly.
inline i16 to_s16(f32 x) {
    if (!(x == x)) return 0;  // NaN
    const f32 v = std::floor(x * 32768.0f + 0.5f);
    if (v >= 32767.0f) return 32767;
    if (v <= -32768.0f) return -32768;
    return static_cast<i16>(v);
}

Status decode_sound(const void* data, usize size, u32 target_rate, const char* name, Decoded* out) {
    if (!data || size == 0) return make_error(ErrorCode::Corrupt, "%s: empty file", name);

    // Probe the native format (channels 0 / rate 0 = keep the file's).
    ma_decoder decoder;
    ma_decoder_config probe = ma_decoder_config_init(ma_format_f32, 0, 0);
    probe.allocationCallbacks = ma_callbacks(MemTag::Temp);
    ma_result r = ma_decoder_init_memory(data, size, &probe, &decoder);
    if (r != MA_SUCCESS) {
        return make_error(r == MA_NO_BACKEND ? ErrorCode::Unsupported : ErrorCode::Corrupt, "%s: cannot decode (%s)",
                          name, ma_result_description(r));
    }
    ma_format format = ma_format_unknown;
    ma_uint32 channels = 0, rate = 0;
    r = ma_decoder_get_data_format(&decoder, &format, &channels, &rate, nullptr, 0);
    ma_decoder_uninit(&decoder);
    if (r != MA_SUCCESS || channels == 0 || channels > kMaxSourceChannels || rate < 1000 || rate > 768000) {
        return make_error(ErrorCode::Corrupt, "%s: invalid format (%u channels, %u Hz)", name, channels, rate);
    }

    // Decode as f32 at the device rate, mono or stereo (miniaudio downmixes
    // more channels and runs its linear resampler with a 4th-order low-pass).
    const u32 out_channels = channels >= 2 ? 2u : 1u;
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, out_channels, target_rate);
    cfg.allocationCallbacks = ma_callbacks(MemTag::Temp);
    r = ma_decoder_init_memory(data, size, &cfg, &decoder);
    if (r != MA_SUCCESS) {
        return make_error(ErrorCode::Corrupt, "%s: cannot decode (%s)", name, ma_result_description(r));
    }

    ma_uint64 expected = 0;
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &expected) == MA_SUCCESS && expected > 0 &&
        expected <= kAudioMaxSoundFrames) {
        out->pcm.reserve(static_cast<usize>(expected + 16) * out_channels);
    }

    f32 chunk[kDecodeChunkFrames * 2];
    u64 total = 0;
    Status status;
    for (;;) {
        ma_uint64 got = 0;
        r = ma_decoder_read_pcm_frames(&decoder, chunk, kDecodeChunkFrames, &got);
        if (got > kDecodeChunkFrames) got = 0;  // defensive: never trust a count blindly
        if (got > 0) {
            if (total + got > kAudioMaxSoundFrames) {
                status = make_error(ErrorCode::LimitExceeded, "%s: longer than %u frames", name, kAudioMaxSoundFrames);
                break;
            }
            const usize base = out->pcm.size();
            const usize count = static_cast<usize>(got) * out_channels;
            out->pcm.resize_uninitialized(base + count);
            i16* dst = out->pcm.data() + base;
            for (usize i = 0; i < count; ++i) dst[i] = to_s16(chunk[i]);
            total += got;
        }
        if (r != MA_SUCCESS || got == 0) break;  // MA_AT_END or a decode error ends the file
    }
    ma_decoder_uninit(&decoder);
    if (!status) return status;
    if (total == 0) return make_error(ErrorCode::Corrupt, "%s: no audio frames", name);

    out->frames = static_cast<u32>(total);
    out->channels = out_channels;
    out->source_rate = rate;
    out->source_channels = channels;
    return {};
}

u64 path_key(const char* normalised) { return hash_string(normalised); }
u64 memory_key(std::string_view name) { return hash_string(name, 0x6d656d736e64ull); }  // distinct seed

// Copies the decoded PCM into a right-sized AudioSfx block and registers it.
Result<SoundId> register_sound(const char* key_name, u64 key, Decoded& decoded) {
    AudioState& s = state();
    const u64 bytes = static_cast<u64>(decoded.frames) * decoded.channels * sizeof(i16);
    const MemStats sfx = mem_stats(MemTag::AudioSfx);
    if (sfx.budget > 0 && static_cast<u64>(sfx.current) + bytes > sfx.budget) {
        return make_error(ErrorCode::LimitExceeded,
                          "%s: %llu bytes would exceed the audio.sfx budget (%lld of %llu used)", key_name,
                          static_cast<unsigned long long>(bytes), static_cast<long long>(sfx.current),
                          static_cast<unsigned long long>(sfx.budget));
    }
    i16* pcm = static_cast<i16*>(mem_alloc(static_cast<usize>(bytes), kMemMinAlign, MemTag::AudioSfx));
    if (!pcm)
        return make_error(ErrorCode::OutOfMemory, "%s: out of memory (%llu bytes)", key_name,
                          static_cast<unsigned long long>(bytes));
    std::memcpy(pcm, decoded.pcm.data(), static_cast<usize>(bytes));

    SoundData& sd = s.sounds.emplace_back();
    sd.pcm = pcm;
    sd.info.path.assign(key_name);
    sd.info.frames = decoded.frames;
    sd.info.channels = decoded.channels;
    sd.info.source_rate = decoded.source_rate;
    sd.info.source_channels = decoded.source_channels;
    sd.info.bytes = bytes;
    const u32 index = static_cast<u32>(s.sounds.size() - 1);
    s.sound_by_path.insert(key, index);
    return SoundId{index + 1};
}

// Lower-cases a definition name into out; false when empty or too long.
bool def_key(std::string_view name, FixedString<64>* out) {
    if (name.empty() || name.size() > FixedString<64>::capacity()) return false;
    out->assign(name);
    str_to_lower(out->data(), out->size());
    return true;
}

bool parse_class(std::string_view text, SoundClass* out) {
    struct Entry {
        const char* name;
        SoundClass cls;
    };
    static constexpr Entry kEntries[] = {
        {"world", SoundClass::World},         {"ambient", SoundClass::World}, {"footstep", SoundClass::Footstep},
        {"spell", SoundClass::Spell},         {"voice", SoundClass::Voice},   {"ui", SoundClass::Ui},
        {"objective", SoundClass::Objective},
    };
    for (const Entry& e : kEntries) {
        if (str_iequal(text, e.name)) {
            *out = e.cls;
            return true;
        }
    }
    return false;
}

f32 sanitize(f32 v, f32 lo, f32 hi, f32 fallback) {
    if (!(v == v)) return fallback;
    return v < lo ? lo : (v > hi ? hi : v);
}

}  // namespace

const SoundData* sound_data(SoundId id) {
    AudioState& s = state();
    if (!id.valid() || id.value > s.sounds.size()) return nullptr;
    return &s.sounds[id.value - 1];
}

void sounds_free_all() {
    AudioState& s = state();
    for (SoundData& sd : s.sounds) {
        mem_free(sd.pcm);
        sd.pcm = nullptr;
    }
    s.sounds.reset();
    s.sound_by_path = HashMap<u64, u32>(MemTag::AudioSfx);
    for (SoundDef& def : s.defs) def.sound = SoundId{};
}

void defs_clear() {
    AudioState& s = state();
    s.defs.reset();
    s.def_by_name = HashMap<u64, u32>(MemTag::AudioSfx);
}

}  // namespace audio_detail

using namespace audio_detail;

// ---------------------------------------------------------------------------
// Public: sounds
// ---------------------------------------------------------------------------

Result<SoundId> sound_try_load(std::string_view path) {
    AudioState& s = state();
    if (!s.initialized) return make_error(ErrorCode::Internal, "audio is not initialised");
    char norm[kFsMaxPath];
    if (!normalize_path(path, norm, sizeof(norm))) {
        return make_error(ErrorCode::InvalidArgument, "invalid sound path '%.*s'",
                          static_cast<int>(path.size() > 200 ? 200 : path.size()), path.data());
    }
    if (std::strlen(norm) > FixedString<128>::capacity()) {
        return make_error(ErrorCode::InvalidArgument, "sound path too long: %s", norm);
    }
    const u64 key = path_key(norm);
    if (const u32* index = s.sound_by_path.find(key)) {
        if (std::strcmp(s.sounds[*index].info.path.c_str(), norm) == 0) return SoundId{*index + 1};
        return make_error(ErrorCode::Internal, "sound path hash collision: %s vs %s", norm,
                          s.sounds[*index].info.path.c_str());
    }
    if (s.sounds.size() >= kAudioMaxSounds) {
        return make_error(ErrorCode::LimitExceeded, "%s: too many sounds (max %u)", norm, kAudioMaxSounds);
    }
    Result<Blob> file = fs_read(norm, MemTag::Temp);
    if (!file) return error_with_context(file.error(), "sound");
    Decoded decoded;
    GRIM_TRY(decode_sound(file->data(), file->size(), s.config.sample_rate, norm, &decoded));
    return register_sound(norm, key, decoded);
}

SoundId sound_load(std::string_view path) {
    Result<SoundId> r = sound_try_load(path);
    if (!r) {
        log_error("%s", r.error().message);
        return SoundId{};
    }
    return r.value();
}

Result<SoundId> sound_load_memory(std::string_view name, const void* data, usize size) {
    AudioState& s = state();
    if (!s.initialized) return make_error(ErrorCode::Internal, "audio is not initialised");
    FixedString<128> label(name);
    if (name.empty()) return make_error(ErrorCode::InvalidArgument, "sound_load_memory: empty name");
    const u64 key = memory_key(label.view());
    if (const u32* index = s.sound_by_path.find(key)) {
        if (s.sounds[*index].info.path.view() == label.view()) return SoundId{*index + 1};
        return make_error(ErrorCode::Internal, "sound name hash collision: %s", label.c_str());
    }
    if (s.sounds.size() >= kAudioMaxSounds) {
        return make_error(ErrorCode::LimitExceeded, "%s: too many sounds (max %u)", label.c_str(), kAudioMaxSounds);
    }
    Decoded decoded;
    GRIM_TRY(decode_sound(data, size, s.config.sample_rate, label.c_str(), &decoded));
    return register_sound(label.c_str(), key, decoded);
}

const SoundInfo* sound_info(SoundId id) {
    const SoundData* sd = sound_data(id);
    return sd ? &sd->info : nullptr;
}

u32 sound_count() { return static_cast<u32>(state().sounds.size()); }

// ---------------------------------------------------------------------------
// Public: definitions
// ---------------------------------------------------------------------------

Status sound_defs_load(std::string_view path, bool precache) {
    AudioState& s = state();
    if (!s.initialized) return make_error(ErrorCode::Internal, "audio is not initialised");
    FixedString<256> source(path);
    Result<Blob> text = fs_read_text(path, MemTag::Temp);
    if (!text) return error_with_context(text.error(), "sound definitions");
    GdfDocument doc(MemTag::Temp);
    GRIM_TRY(gdf_parse(text->text(), source.c_str(), doc));

    u32 loaded = 0;
    for (const GdfNode& node : doc.root().children()) {
        if (node.key != "sound") {
            log_warn("%s:%u: unknown statement '%.*s' (expected 'sound')", source.c_str(), node.line,
                     static_cast<int>(node.key.size()), node.key.data());
            continue;
        }
        SoundDef def;
        if (!def_key(node.value(0), &def.name)) {
            log_warn("%s:%u: sound needs a name of 1..63 characters", source.c_str(), node.line);
            continue;
        }
        const std::string_view file = node.get_str("file");
        if (file.empty() || file.size() > FixedString<128>::capacity()) {
            log_warn("%s:%u: sound '%s' has no valid 'file'", source.c_str(), node.line, def.name.c_str());
            continue;
        }
        def.file.assign(file);
        def.volume = sanitize(node.get_f32("volume", 1.0f), 0.0f, 4.0f, 1.0f);
        def.loop = node.get_bool("loop", false);
        def.audible = sanitize(node.get_f32("audible", kDefaultAudibleRadius), 0.0f, 1.0e6f, kDefaultAudibleRadius);
        const i32 priority = node.get_i32("priority", kSoundPriorityDefault);
        def.priority = priority < kSoundPriorityMin ? kSoundPriorityMin
                                                    : (priority > kSoundPriorityMax ? kSoundPriorityMax : priority);
        if (priority != def.priority) {
            log_warn("%s:%u: sound '%s' priority %d clamped to %d", source.c_str(), node.line, def.name.c_str(),
                     priority, def.priority);
        }
        const std::string_view cls = node.get_str("class", "world");
        if (!parse_class(cls, &def.sound_class)) {
            log_warn("%s:%u: sound '%s' has unknown class '%.*s' (using world)", source.c_str(), node.line,
                     def.name.c_str(), static_cast<int>(cls.size()), cls.data());
        }
        for (const GdfNode& child : node.children()) {
            const std::string_view k = child.key;
            if (k != "file" && k != "volume" && k != "loop" && k != "audible" && k != "class" && k != "priority") {
                log_warn("%s:%u: sound '%s': unknown key '%.*s'", source.c_str(), child.line, def.name.c_str(),
                         static_cast<int>(k.size()), k.data());
            }
        }

        const u64 key = hash_string(def.name.view());
        if (const u32* existing = s.def_by_name.find(key)) {
            SoundDef& old = s.defs[*existing];
            if (old.name.view() != def.name.view()) {
                log_warn("%s:%u: sound name hash collision '%s' / '%s' (skipped)", source.c_str(), node.line,
                         def.name.c_str(), old.name.c_str());
                continue;
            }
            old = def;  // later definitions replace earlier ones
        } else {
            if (s.defs.size() >= kAudioMaxSoundDefs) {
                log_warn("%s: more than %u sound definitions; ignoring the rest", source.c_str(), kAudioMaxSoundDefs);
                break;
            }
            s.defs.push_back(def);
            s.def_by_name.insert(key, static_cast<u32>(s.defs.size() - 1));
        }
        ++loaded;
    }
    log_info("audio: %u sound definitions from %s", loaded, source.c_str());
    if (precache) sound_defs_precache();
    return {};
}

void sound_defs_precache() {
    AudioState& s = state();
    if (!s.initialized) return;
    for (SoundDef& def : s.defs) {
        if (def.sound.valid()) continue;
        Result<SoundId> r = sound_try_load(def.file.view());
        if (!r) {
            log_warn("audio: sound '%s': %s", def.name.c_str(), r.error().message);
            continue;
        }
        def.sound = r.value();
    }
}

SoundDefId sound_def_find(std::string_view name) {
    AudioState& s = state();
    FixedString<64> key_name;
    if (!def_key(name, &key_name)) return SoundDefId{};
    const u32* index = s.def_by_name.find(hash_string(key_name.view()));
    if (!index || s.defs[*index].name.view() != key_name.view()) return SoundDefId{};
    return SoundDefId{*index + 1};
}

const SoundDef* sound_def_get(SoundDefId id) {
    AudioState& s = state();
    if (!id.valid() || id.value > s.defs.size()) return nullptr;
    return &s.defs[id.value - 1];
}

u32 sound_def_count() { return static_cast<u32>(state().defs.size()); }

}  // namespace grim
