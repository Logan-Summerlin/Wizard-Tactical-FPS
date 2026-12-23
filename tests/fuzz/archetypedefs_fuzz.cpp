// Fuzz target: archetype definitions (game/shared/archetypes.h, ArchetypeTable::load_gdf). Input: archetypes.gdf text.
#include <memory>

#include "game/shared/archetypes.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace game;
using namespace grim_fuzz;

void check_signature(const SignatureDef& s) {
    check(s.max_charges >= 1 && s.charges <= s.max_charges);
    for (const f32 v : {s.range, s.rise_time, s.health, s.duration, s.dissolve_time, s.speed, s.radius, s.lifetime,
                        s.status_duration, s.damage_taken_mult}) {
        check(std::isfinite(v));
    }
    check(finite(s.size));
}

void check_table(const ArchetypeTable& t) {
    check(t.count() <= kMaxArchetypes && t.signature_count() <= kMaxSignatures);
    for (u32 i = 0; i < t.signature_count(); ++i) check_signature(t.signature(i));
    u32 playable = 0;
    for (u32 i = 0; i < t.count(); ++i) {
        const ArchetypeDef& a = t.at(i);
        const i32 found = t.find_id(a.name.view());
        check(!a.name.empty() && found >= 0 && static_cast<u32>(found) <= i);
        check(a.signature < static_cast<i32>(t.signature_count()));
        const SignatureDef* sig = t.signature_of(static_cast<i32>(i));
        check((sig != nullptr) == (a.signature >= 0));
        if (a.playable) check(sig && sig->executable() && t.playable_id(playable++) == static_cast<i32>(i));
        check(finite(grim::Vec3(a.passive.recharge_time_mult, a.passive.heal_on_kill, a.passive.heal_max_health)));
    }
    check(t.playable_count() == playable && t.playable_id(playable) == -1);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 64 * 1024) return 0;
    const std::string_view text = as_text(data, size);
    const auto table = std::make_unique<ArchetypeTable>();
    if (!table->load_gdf(text, "fuzz.gdf").ok()) {
        check(table->count() == 0);  // an error leaves the table empty
        return 0;
    }
    check_table(*table);
    const auto again = std::make_unique<ArchetypeTable>();  // deterministic
    check(again->load_gdf(text, "fuzz.gdf").ok() && again->sim_hash() == table->sim_hash());
    return 0;
}
