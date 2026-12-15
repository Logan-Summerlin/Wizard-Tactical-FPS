// GameSystem registry (docs/design/game.md 9).
#include "game/server/game_system.h"

#include <cstring>

#include "engine/core/log.h"

namespace game {

namespace {

struct SystemRegistry {
    GameSystem systems[kMaxGameSystems];
    u32 count = 0;
};

SystemRegistry& registry() {
    static SystemRegistry r;
    return r;
}

bool before(const GameSystem& a, const GameSystem& b) {
    if (a.order != b.order) return a.order < b.order;
    return std::strcmp(a.name, b.name) < 0;
}

}  // namespace

bool register_game_system(const GameSystem& system) {
    if (!system.name || !system.name[0]) {
        grim::log_error("game systems: a system needs a name");
        return false;
    }
    SystemRegistry& r = registry();
    unregister_game_system(system.name);
    if (r.count >= kMaxGameSystems) {
        grim::log_error("game systems: table full (%u), '%s' not registered", kMaxGameSystems, system.name);
        return false;
    }
    // Insertion sort by (order, name): deterministic call order.
    u32 pos = r.count;
    while (pos > 0 && before(system, r.systems[pos - 1])) {
        r.systems[pos] = r.systems[pos - 1];
        --pos;
    }
    r.systems[pos] = system;
    ++r.count;
    return true;
}

bool unregister_game_system(const char* name) {
    if (!name) return false;
    SystemRegistry& r = registry();
    for (u32 i = 0; i < r.count; ++i) {
        if (std::strcmp(r.systems[i].name, name) != 0) continue;
        for (u32 j = i; j + 1 < r.count; ++j) r.systems[j] = r.systems[j + 1];
        --r.count;
        r.systems[r.count] = GameSystem{};
        return true;
    }
    return false;
}

u32 game_system_count() { return registry().count; }

const GameSystem& game_system(u32 index) {
    SystemRegistry& r = registry();
    return r.systems[index < r.count ? index : 0];
}

}  // namespace game
