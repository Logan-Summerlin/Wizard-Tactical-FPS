// Fuzz target: the BSP entity lump parser (engine/bsp/entity_list.h). Input: entity text (Quake style { "key" "value" }
// blocks).
#include "engine/bsp/entity_list.h"

#include <algorithm>

#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

void check_entity(const EntityList& ents, u32 e) {
    const u32 pairs = ents.pair_count(e);
    check(pairs <= EntityList::kMaxPairsPerEntity);
    for (u32 p = 0; p < std::min(pairs, 64u); ++p) {  // bounded: O(pairs^2)
        const std::string_view key = ents.key(e, p);
        std::string_view last = ents.value_at(e, p);
        check(key.size() <= EntityList::kMaxKeyLength && last.size() <= EntityList::kMaxValueLength);
        for (u32 q = p + 1; q < pairs; ++q) {
            if (ents.key(e, q) == key) last = ents.value_at(e, q);
        }
        check(ents.has(e, key) && ents.value(e, key) == last);  // the last occurrence of a key wins
    }
    check(ents.key(e, pairs).empty() && ents.value_at(e, pairs).empty());
    consume(ents.value_f32(e, "light", 1.0f) + ents.value_angles(e).pitch);
    consume(ents.value_i32(e, "spawnflags", 3));
    consume(ents.model_index(e));
    Vec3 v;
    if (ents.try_value_vec3(e, "origin", &v)) check(ents.origin(e).x == v.x || std::isnan(v.x));
}

// The class scans find entity `e` by its own class name.
void check_class_scan(const EntityList& ents, u32 e) {
    const std::string_view cls = ents.classname(e);
    bool saw_self = false;
    ents.for_each_class(cls, [&](u32 i) {
        check(ents.classname(i) == cls);
        saw_self = saw_self || i == e;
    });
    check(saw_self);
    const i32 first = ents.find_first(cls);
    check(first >= 0 && static_cast<u32>(first) <= e && ents.classname(static_cast<u32>(first)) == cls);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    EntityList ents;
    if (!ents.parse(as_text(data, size), MemTag::Temp)) {
        check(ents.empty() && ents.count() == 0);
        return 0;
    }
    check(ents.count() <= EntityList::kMaxEntities);
    for (u32 e = 0; e < std::min(ents.count(), 2048u); ++e) check_entity(ents, e);
    for (u32 e = 0; e < std::min(ents.count(), 32u); ++e) check_class_scan(ents, e);
    check(ents.pair_count(ents.count()) == 0 && ents.classname(ents.count()).empty());
    const EntityList moved(std::move(ents));
    if (moved.count() > 0) consume(moved.classname(0).size());
    return 0;
}
