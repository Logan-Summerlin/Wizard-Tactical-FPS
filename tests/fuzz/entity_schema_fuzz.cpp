// Fuzz target: the entity schema and the entity validator (engine/core/entity_schema.h). Input: schema text, optionally
// followed by "\n%%ENTITIES%%\n" and an entity lump.
#include "engine/core/entity_schema.h"

#include <string>

#include "engine/bsp/entity_list.h"
#include "engine/bsp/entity_list_source.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

void check_class(const EntitySchema& s, u32 index) {
    const SchemaClass& c = s.classes()[index];
    check(!c.name.empty() && s.find_class(c.name) == &c);  // names are unique
    for (const u32 b : s.bases(c)) {
        check(b < index && s.class_at(b).kind == SchemaClassKind::Base);  // bases are defined earlier: no cycles
    }
    for (const SchemaFlag& f : s.flags(c)) {
        check(f.bit != 0 && (f.bit & (f.bit - 1)) == 0 && (s.flag_mask(c) & f.bit) != 0);
    }
    for (const SchemaField& f : s.fields(c)) {
        check(f.type < SchemaFieldType::Count && !f.label.empty());
        check(f.type != SchemaFieldType::Choices || f.choice_count > 0);
        check(!f.has_min || !f.has_max || f.min <= f.max);
        for (const SchemaChoice& ch : s.choices(f)) check(!ch.value.empty());
    }
    u32 seen = 0;
    s.for_each_field(c, [&](const SchemaField& f) {
        ++seen;
        check(s.find_field(c, f.name) == &f);
    });
    check(seen >= c.field_count);
}

struct Tally {
    u32 errors = 0;
    u32 warnings = 0;
    std::string lines;
};

void tally(const SchemaDiagnostic& d, void* user) {
    Tally& t = *static_cast<Tally*>(user);
    check(d.message[0] != '\0');
    (d.severity == SchemaSeverity::Error ? t.errors : t.warnings) += 1;
    t.lines.append(std::to_string(d.entity)).append(d.key).append(d.message).append("\n");
}

// The counts match the diagnostics delivered.
Tally validate(const EntitySchema& schema, const EntityList& list) {
    Tally t;
    const SchemaValidation v = entity_schema_validate(schema, EntityListSource(list), &tally, &t);
    check(v.errors == t.errors && v.warnings == t.warnings);
    return t;
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    static constexpr std::string_view kMarker = "\n%%ENTITIES%%\n";
    const std::string_view all = as_text(data, size);
    const size_t at = all.find(kMarker);
    EntitySchema schema(MemTag::Temp);
    if (!schema.parse(all.substr(0, at), "fuzz.gdf")) {
        check(schema.classes().empty());
        return 0;
    }
    for (u32 i = 0; i < schema.classes().size(); ++i) check_class(schema, i);
    EntityList list;
    const std::string_view entities =
        at == std::string_view::npos ? std::string_view() : all.substr(at + kMarker.size());
    if (list.parse(entities, MemTag::Temp)) check(validate(schema, list).lines == validate(schema, list).lines);
    return 0;
}
