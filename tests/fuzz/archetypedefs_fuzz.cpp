// Fuzz target: archetype definitions (game/shared/archetypes.h, MVP M8):
// ArchetypeTable::load_gdf on hostile archetypes.gdf text (archetypes,
// signatures, passives, the keys of later phases).
//
// Input: GDF text. Checks: at most kMaxArchetypes archetypes and
// kMaxSignatures signatures; every archetype finds itself by name (the first
// of equal names); a signature index names a signature of the table; a
// playable archetype has an executable signature, and the playable ids are
// the playable archetypes in file order; the passive's numbers are finite;
// a signature's numbers are finite and its charges at most its max_charges
// (at least 1); loading the same text again gives the same table (sim hash) --
// the loader is deterministic.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string_view>

#include "game/shared/archetypes.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using game::ArchetypeTable;

void check(bool ok) {
    if (!ok) std::abort();  // invariant violated: a real bug, keep the crash
}

bool finite(grim::f32 v) { return std::isfinite(v); }

void check_signature(const game::SignatureDef& s) {
    check(s.max_charges >= 1 && s.charges <= s.max_charges);
    for (const grim::f32 v : {s.range, s.rise_time, s.health, s.duration, s.dissolve_time, s.speed, s.radius,
                              s.lifetime, s.status_duration, s.damage_taken_mult, s.size.x, s.size.y, s.size.z}) {
        check(finite(v));
    }
}

void check_table(const ArchetypeTable& t) {
    check(t.count() <= game::kMaxArchetypes);
    check(t.signature_count() <= game::kMaxSignatures);
    for (grim::u32 i = 0; i < t.signature_count(); ++i) check_signature(t.signature(i));
    grim::u32 playable = 0;
    for (grim::u32 i = 0; i < t.count(); ++i) {
        const game::ArchetypeDef& a = t.at(i);
        check(!a.name.empty());
        const grim::i32 found = t.find_id(a.name.view());
        check(found >= 0 && static_cast<grim::u32>(found) <= i);
        check(a.signature < static_cast<grim::i32>(t.signature_count()));
        const game::SignatureDef* sig = t.signature_of(static_cast<grim::i32>(i));
        check((sig != nullptr) == (a.signature >= 0));
        if (a.playable) {
            check(sig && sig->executable());
            check(t.playable_id(playable) == static_cast<grim::i32>(i));
            ++playable;
        }
        check(finite(a.passive.recharge_time_mult) && finite(a.passive.heal_on_kill) &&
              finite(a.passive.heal_max_health));
    }
    check(t.playable_count() == playable);
    check(t.playable_id(playable) == -1);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* /*argc*/, char*** /*argv*/) {
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 64 * 1024) return 0;
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    auto table = std::make_unique<ArchetypeTable>();
    if (!table->load_gdf(text, "fuzz.gdf").ok()) {
        check(table->count() == 0);  // an error leaves the table empty
        return 0;
    }
    check_table(*table);
    // Deterministic: a second load of the same text gives the same table.
    auto again = std::make_unique<ArchetypeTable>();
    check(again->load_gdf(text, "fuzz.gdf").ok());
    check(again->sim_hash() == table->sim_hash());
    check(again->count() == table->count());
    return 0;
}
