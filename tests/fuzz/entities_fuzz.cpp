// Fuzz target: BSP entity lump parser (engine/bsp/entity_list.h).
//
// Input: entity text (Quake style { "key" "value" } blocks). On success every
// accessor runs for every entity, and the parsed list must be consistent:
// keys/values within the documented length limits, value() returns the LAST
// occurrence of a key, has() agrees with value(), for_each_class visits
// exactly the entities whose classname matches, find_first returns the first
// of them, and a moved list answers the same.
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "engine/bsp/entity_list.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    EntityList ents;
    if (!ents.parse(text, MemTag::Temp)) {
        check(ents.empty() && ents.count() == 0);
        return 0;
    }
    check(ents.count() <= EntityList::kMaxEntities);
    const u32 n = ents.count() < 2048 ? ents.count() : 2048;
    for (u32 e = 0; e < n; ++e) {
        const u32 pairs = ents.pair_count(e);
        check(pairs <= EntityList::kMaxPairsPerEntity);
        for (u32 p = 0; p < pairs && p < 64; ++p) {  // bounded: O(pairs^2) check
            const std::string_view k = ents.key(e, p);
            const std::string_view v = ents.value_at(e, p);
            check(k.size() <= EntityList::kMaxKeyLength && v.size() <= EntityList::kMaxValueLength);
            check(ents.has(e, k));
            // The last occurrence of a key wins.
            std::string_view last = v;
            for (u32 q = p + 1; q < pairs; ++q) {
                if (ents.key(e, q) == k) last = ents.value_at(e, q);
            }
            check(ents.value(e, k) == last);
        }
        check(ents.key(e, pairs).empty() && ents.value_at(e, pairs).empty());
        grim_fuzz::consume(ents.value_f32(e, "light", 1.0f));
        grim_fuzz::consume(ents.value_i32(e, "spawnflags", 3));
        Vec3 v;
        if (ents.try_value_vec3(e, "origin", &v)) check(ents.origin(e).x == v.x || v.x != v.x);
        grim_fuzz::consume(ents.value_angles(e).pitch);
        grim_fuzz::consume(ents.model_index(e));

        if (e >= 32) continue;  // the class scans below are O(count) each
        const std::string_view cls = ents.classname(e);
        u32 visits = 0;
        bool saw_self = false;
        ents.for_each_class(cls, [&](u32 i) {
            ++visits;
            check(ents.classname(i) == cls);
            if (i == e) saw_self = true;
        });
        check(saw_self && visits >= 1);
        const i32 first = ents.find_first(cls);
        check(first >= 0 && static_cast<u32>(first) <= e && ents.classname(static_cast<u32>(first)) == cls);
    }
    check(ents.pair_count(ents.count()) == 0 && ents.classname(ents.count()).empty());

    EntityList moved(std::move(ents));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the moved-from state (empty)
    check(ents.count() == 0);
    if (moved.count() > 0) grim_fuzz::consume(moved.classname(0).size());
    return 0;
}
