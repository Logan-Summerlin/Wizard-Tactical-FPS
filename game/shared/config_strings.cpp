// Config string table (docs/design/game.md 4).
#include "game/shared/config_strings.h"

#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace game {

void ConfigStrings::clear() {
    for (u32 i = 0; i < kCsCount; ++i) {
        strings_[i].clear();
        modified_[i] = 0;
    }
    serial_ = 0;
}

bool ConfigStrings::set(u32 index, std::string_view text) {
    if (index >= kCsCount) return false;
    if (strings_[index].view() == text) return true;
    const bool fits = strings_[index].assign(text);
    modified_[index] = ++serial_;
    return fits;
}

std::string_view ConfigStrings::get(u32 index) const {
    return index < kCsCount ? strings_[index].view() : std::string_view();
}

u16 ConfigStrings::find(u32 base, u32 count, std::string_view name) const {
    if (name.empty()) return 0;
    for (u32 i = 1; i < count; ++i) {
        if (strings_[base + i].empty()) break;  // ranges fill from index 1 without holes
        if (grim::str_iequal(strings_[base + i].view(), name)) return static_cast<u16>(i);
    }
    return 0;
}

u16 ConfigStrings::find_or_add(u32 base, u32 count, std::string_view name) {
    if (name.empty() || name.size() >= kConfigStringLength) {
        if (!name.empty()) {
            grim::log_warn("config strings: name too long (%zu chars): %.*s", name.size(), static_cast<int>(name.size()),
                           name.data());
        }
        return 0;
    }
    for (u32 i = 1; i < count; ++i) {
        if (strings_[base + i].empty()) {
            set(base + i, name);
            return static_cast<u16>(i);
        }
        if (grim::str_iequal(strings_[base + i].view(), name)) return static_cast<u16>(i);
    }
    grim::log_warn("config strings: range at %u is full (%u entries), '%.*s' not registered", base, count,
                   static_cast<int>(name.size()), name.data());
    return 0;
}

u64 ConfigStrings::hash() const {
    grim::Hasher64 h(0x5350454C4C435331ull);  // "SPELLCS1"
    for (u32 i = 0; i < kCsCount; ++i) {
        if (strings_[i].empty()) continue;
        const u32 index = i;
        h.update(&index, sizeof(index));
        h.update(strings_[i].c_str(), strings_[i].size());
    }
    return h.digest();
}

}  // namespace game
