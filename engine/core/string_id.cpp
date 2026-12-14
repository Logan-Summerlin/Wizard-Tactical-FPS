// StringId name registry (dev builds; see string_id.h).
#include "engine/core/string_id.h"

#include <cstring>
#include <mutex>
#include <new>

#include "engine/core/log.h"
#include "engine/core/memory.h"

namespace grim {

#if GRIM_STRING_ID_NAMES
namespace {

constexpr usize kRegistrySlots = 16384;  // power of two; open addressing
constexpr usize kStringPoolBlock = 64 * kKiB;

struct Entry {
    u64 hash;
    const char* text;
};

struct Registry {
    std::mutex mutex;
    Entry* entries = nullptr;  // allocated on first use
    usize count = 0;
    BlockArena strings;
    bool full_reported = false;
};

// Never destroyed: names stay printable from static destructors. The memory
// remains reachable, so leak checkers do not report it.
Registry& registry() {
    alignas(Registry) static unsigned char storage[sizeof(Registry)];
    static Registry* r = new (storage) Registry();
    return *r;
}

void register_name(std::string_view text, u64 hash) {
    if (hash == 0) return;
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (!r.entries) {
        r.entries = static_cast<Entry*>(mem_alloc(sizeof(Entry) * kRegistrySlots, alignof(Entry), MemTag::Core));
        if (!r.entries) return;
        std::memset(r.entries, 0, sizeof(Entry) * kRegistrySlots);
        r.strings.init(kStringPoolBlock, MemTag::Core);
    }
    usize i = static_cast<usize>(hash_mix64(hash)) & (kRegistrySlots - 1);
    for (usize probes = 0; probes < kRegistrySlots; ++probes) {
        Entry& e = r.entries[i];
        if (!e.text) break;
        if (e.hash == hash) {
            if (std::strlen(e.text) != text.size() || std::memcmp(e.text, text.data(), text.size()) != 0) {
                log_error("StringId collision: '%s' and '%.*s' both hash to %016llx", e.text, static_cast<int>(text.size()),
                          text.data(), static_cast<unsigned long long>(hash));
            }
            return;
        }
        i = (i + 1) & (kRegistrySlots - 1);
    }
    if (r.count + 1 >= kRegistrySlots * 3 / 4) {
        if (!r.full_reported) {
            log_warn("StringId registry full (%zu names); further names are not recorded", r.count);
            r.full_reported = true;
        }
        return;
    }
    char* copy = static_cast<char*>(r.strings.alloc(text.size() + 1, 1));
    std::memcpy(copy, text.data(), text.size());
    copy[text.size()] = '\0';
    r.entries[i].hash = hash;
    r.entries[i].text = copy;
    ++r.count;
}

}  // namespace
#endif

StringId string_id(std::string_view text) {
    const StringId id = make_string_id(text);
#if GRIM_STRING_ID_NAMES
    register_name(text, id.value);
#endif
    return id;
}

void string_id_register(std::string_view text) {
#if GRIM_STRING_ID_NAMES
    register_name(text, fnv1a64(text));
#else
    GRIM_UNUSED(text);
#endif
}

const char* string_id_name(StringId id) {
    if (id.value == 0) return "";
#if GRIM_STRING_ID_NAMES
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (!r.entries) return "<unregistered>";
    usize i = static_cast<usize>(hash_mix64(id.value)) & (kRegistrySlots - 1);
    for (usize probes = 0; probes < kRegistrySlots; ++probes) {
        const Entry& e = r.entries[i];
        if (!e.text) break;
        if (e.hash == id.value) return e.text;
        i = (i + 1) & (kRegistrySlots - 1);
    }
#endif
    return "<unregistered>";
}

}  // namespace grim
