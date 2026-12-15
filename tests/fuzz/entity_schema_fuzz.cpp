// Fuzz target: entity schema (engine/core/entity_schema.h) and the entity
// validator.
//
// Input: schema text, optionally followed by "\n%%ENTITIES%%\n" and an entity
// lump. Parses the schema; on success checks its invariants (every base index
// names an earlier base class, choice/field/flag ranges lie inside the
// tables, flags are single bits, inheritance lookups terminate and agree with
// for_each_field) and validates the entities against it twice: the findings
// must be identical (determinism) and their counts must match the result.
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "engine/bsp/entity_list.h"
#include "engine/bsp/entity_list_source.h"
#include "engine/core/entity_schema.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

void check(bool ok) {
    if (!ok) std::abort();  // invariant violated: a real bug, keep the crash
}

struct Tally {
    grim::u32 errors = 0;
    grim::u32 warnings = 0;
    std::vector<std::string> lines;
};

void tally(const grim::SchemaDiagnostic& d, void* user) {
    Tally& t = *static_cast<Tally*>(user);
    check(d.message[0] != '\0');
    (d.severity == grim::SchemaSeverity::Error ? t.errors : t.warnings) += 1;
    t.lines.emplace_back(std::to_string(d.entity) + "|" + std::string(d.key) + "|" + d.message);
}

void check_schema(const grim::EntitySchema& s) {
    const auto classes = s.classes();
    for (grim::u32 ci = 0; ci < classes.size(); ++ci) {
        const grim::SchemaClass& c = classes[ci];
        check(!c.name.empty());
        check(s.find_class(c.name) == &c);  // names are unique
        for (const grim::u32 b : s.bases(c)) {
            check(b < ci);  // bases are defined earlier: no cycles
            check(s.class_at(b).kind == grim::SchemaClassKind::Base);
        }
        grim::u32 mask = 0;
        for (const grim::SchemaFlag& f : s.flags(c)) {
            check(f.bit != 0 && (f.bit & (f.bit - 1)) == 0);
            mask |= f.bit;
        }
        check((s.flag_mask(c) & mask) == mask);
        for (const grim::SchemaField& f : s.fields(c)) {
            check(s.find_field(c, f.name) == &f);  // own fields win
            check(f.type < grim::SchemaFieldType::Count);
            check(!f.label.empty());
            check(f.type != grim::SchemaFieldType::Choices || f.choice_count > 0);
            check(!f.has_min || !f.has_max || f.min <= f.max);
            for (const grim::SchemaChoice& ch : s.choices(f)) check(!ch.value.empty());
        }
        grim::u32 seen = 0;
        s.for_each_field(c, [&](const grim::SchemaField& f) {
            ++seen;
            check(s.find_field(c, f.name) == &f);
        });
        check(seen >= c.field_count);
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string_view all(reinterpret_cast<const char*>(data), size);
    std::string_view schema_text = all;
    std::string_view entity_text;
    grim_fuzz::split_at(all, "\n%%ENTITIES%%\n", &schema_text, &entity_text);

    grim::EntitySchema schema(grim::MemTag::Temp);
    if (!schema.parse(schema_text, "fuzz.gdf")) {
        check(schema.classes().empty());
        return 0;
    }
    check_schema(schema);

    grim::EntityList list;
    if (!list.parse(entity_text, grim::MemTag::Temp)) return 0;
    const grim::EntityListSource src(list);
    Tally a;
    const grim::SchemaValidation va = grim::entity_schema_validate(schema, src, &tally, &a);
    check(va.errors == a.errors && va.warnings == a.warnings);
    Tally b;
    const grim::SchemaValidation vb = grim::entity_schema_validate(schema, src, &tally, &b);
    check(vb.errors == va.errors && vb.warnings == va.warnings && a.lines == b.lines);
    return 0;
}
