// Entity schema: the typed definition of every map entity class, loaded from
// GDF (content/defs/entities.gdf; ADR-0016, docs/design/entity-schema.md).
//
// One source of truth for map entities. The same file drives
//   * the TrenchBroom FGD (tools/defc fgd, checked for drift in CI),
//   * the entity catalogue in the docs (tools/defc catalogue),
//   * validation of map sources and compiled maps (grimc entities / validate
//     --schema, through entity_schema_validate below),
//   * the consistency test between the schema and the game's spawn table.
//
// Format (strict: unknown statements, repeated singular keys, bad values and
// references to undefined bases are errors naming the line):
//
//   schema 1
//   note "Text for the FGD header"           // any number, "" for an empty line
//   section "Players"                        // heading before the next class
//
//   base Targetname {                        // a mixin (FGD @BaseClass)
//       field targetname target_source { label "Name"  help "..." }
//   }
//   class info_target_dummy point {          // point | solid (FGD @PointClass / @SolidClass)
//       base        Angle PlayerHull         // bases defined earlier in the file
//       color       255 64 200               // editor colour
//       size        -16 -16 -36 16 16 36     // editor box (mins, maxs)
//       editor_model "{ \"path\": model }"   // FGD model(...) expression, verbatim
//       help        "Training dummy ..."
//       hidden      true                     // valid in maps, not offered by the editor
//       field health integer {
//           label   "Health"
//           default 100
//           min     1                        // validation only: the game clamps
//           max     100000                   // (one statement per line in a block)
//           required true                    // maps must set it
//           hidden  true                     // valid key, not shown in the editor
//       }
//       field ward choices { label "Ward"  default 0
//           choice 0 "None"
//           choice 1 "Ward"
//       }
//       flag 1 "Strafes left and right"      // spawnflags bit, optional "on" default
//   }
//
// Field types (FGD spelling): string integer float choices color255
// target_source target_destination sprite sound studio.
//
// Asset references (checked by `defc defs --content <dir>`, not by map
// validation): an `asset` statement names a kind of asset and says where one
// lives, relative to the project's content directory; a field that names such
// assets says `refers <kind>`:
//
//   asset model {                            // before the fields that refer to it
//       help    "A model source"
//       file    "{}.gltf"                    // {} = the value; several: every file must exist
//   }
//   asset sound {
//       defined_in "sounds/sounds.gdf" sound // a top-level `sound "<value>"` statement of that GDF file
//   }
//   field viewmodel studio { label "Viewmodel"  refers model }
//   field on_hit string {                    // a list mini-language: the value after a word
//       label  "On-hit effects"
//       refers effect after fx decal         // [ decal scorch  fx bolt_impact ] -> scorch, bolt_impact
//   }
//
// A field may have several `refers` statements (one per kind). An empty value
// refers to nothing.
//
// Validation (entity_schema_validate) checks every entity of a map against
// its class: unknown class (error), base class used directly (error), missing
// classname or required key (error), value of the wrong type or not one of the
// choices (error), target_destination naming no target_source (error),
// resource paths with '\\', ':', ".." or a leading '/' (error); unknown key,
// repeated key, value outside min/max and undeclared spawnflags bits
// (warnings). Integers are whole numbers in i32 range ("90" and "90.0", like
// the game reads them). Keys every entity may carry: classname, origin (point
// classes: three numbers), model (solid classes: "*N" after compilation),
// spawnflags (any class; bits it does not declare are a warning) and editor
// bookkeeping keys starting with "_tb_" (TrenchBroom layers/groups).
//
// Inheritance is resolved once at parse time into each class's ancestor list
// (bases depth-first in declaration order, each class once), so lookups are
// linear in the number of ancestors even for diamond-shaped base graphs.
//
// Memory: load-time only. The schema owns its GDF document (all strings are
// views into it) and a few grim::Arrays; validation allocates a temporary
// name table. Never call either per frame or tick.
#pragma once

#include <span>
#include <string_view>

#include "engine/core/array.h"
#include "engine/core/gdf.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

inline constexpr u32 kEntitySchemaVersion = 1;

enum class SchemaFieldType : u8 {
    String,
    Integer,
    Float,
    Choices,
    Color255,
    TargetSource,
    TargetDestination,
    Sprite,
    Sound,
    Studio,
    Count
};
// FGD spelling ("integer", "target_source", ...).
const char* schema_field_type_name(SchemaFieldType type);

enum class SchemaClassKind : u8 { Base, Point, Solid };
// FGD class keyword without '@': "BaseClass", "PointClass", "SolidClass".
const char* schema_class_kind_fgd(SchemaClassKind kind);

struct SchemaChoice {
    std::string_view value;  // as written ("0", "A")
    std::string_view label;
};

struct SchemaFlag {
    u32 bit = 0;  // a single bit (power of two)
    std::string_view label;
    bool on = false;  // default state in the editor
};

// A kind of asset (`asset <name> { ... }`): `file` patterns ({} = the value) that
// must all exist, or a GDF file whose top-level `<statement> <value>` defines it.
struct SchemaAsset {
    std::string_view name;
    std::string_view help;
    u32 first_file = 0;  // EntitySchema::asset_files(asset): patterns
    u32 file_count = 0;
    std::string_view defined_in;  // GDF path relative to the content directory ("" = files)
    std::string_view statement;   // top-level key in it
    u32 line = 0;
};

// `refers <asset> [after <word>...]` of a field: every value names an asset of
// that kind, or (with words) only the value that follows one of the words.
struct SchemaRef {
    u32 asset = 0;       // index into EntitySchema::assets()
    u32 first_word = 0;  // EntitySchema::ref_words(ref)
    u32 word_count = 0;
};

struct SchemaField {
    std::string_view name;
    SchemaFieldType type = SchemaFieldType::String;
    std::string_view label;
    std::string_view help;
    std::string_view default_value;  // as written (meaningful when has_default)
    bool has_default = false;
    bool hidden = false;    // valid key, not shown in the editor
    bool required = false;  // every entity of the class must set it
    bool has_min = false;
    bool has_max = false;
    f64 min = 0.0;
    f64 max = 0.0;
    u32 first_choice = 0;  // EntitySchema::choices(field)
    u32 choice_count = 0;
    u32 first_ref = 0;  // EntitySchema::refs(field)
    u32 ref_count = 0;
    u32 line = 0;
};

// SchemaClass::roles bits and their names in the schema.
inline constexpr u32 kRoleSpawnPoint = 1u << 0;  // "spawn_point"
inline constexpr u32 kRoleNavBlocker = 1u << 1;  // "nav_blocker"

struct SchemaClass {
    std::string_view name;
    SchemaClassKind kind = SchemaClassKind::Point;
    std::string_view help;
    std::string_view section;       // heading that starts before this class ("" = none)
    std::string_view editor_model;  // FGD model(...) expression ("" = none)
    std::string_view size[6];       // mins xyz, maxs xyz as written (has_size)
    std::string_view color[3];      // as written (has_color)
    bool has_size = false;
    bool has_color = false;
    bool hidden = false;
    // What engine tools treat the class as (`role <name>`; not inherited):
    // kRoleSpawnPoint (grimc validate checks it stands in open space),
    // kRoleNavBlocker (a brush entity the navmesh bake treats as a wall).
    u32 roles = 0;
    u32 first_base = 0;  // EntitySchema::bases(cls): class indices
    u32 base_count = 0;
    u32 first_ancestor = 0;  // EntitySchema::ancestors(cls): class indices
    u32 ancestor_count = 0;
    u32 first_field = 0;  // own fields
    u32 field_count = 0;
    u32 first_flag = 0;  // own flags
    u32 flag_count = 0;
    u32 line = 0;
};

class EntitySchema {
public:
    explicit EntitySchema(MemTag tag = MemTag::Game);
    ~EntitySchema() = default;
    EntitySchema(const EntitySchema&) = delete;
    EntitySchema& operator=(const EntitySchema&) = delete;
    EntitySchema(EntitySchema&&) = delete;
    EntitySchema& operator=(EntitySchema&&) = delete;

    // Parses and checks `text`. On error the schema is empty and the message
    // reads "<source_name>:<line>: <what>".
    Status parse(std::string_view text, const char* source_name);
    void clear();

    std::span<const SchemaClass> classes() const { return classes_.span(); }
    std::span<const std::string_view> notes() const { return notes_.span(); }
    std::span<const SchemaField> fields(const SchemaClass& cls) const;  // own fields, file order
    std::span<const SchemaFlag> flags(const SchemaClass& cls) const;    // own flags, file order
    std::span<const SchemaChoice> choices(const SchemaField& field) const;
    std::span<const SchemaAsset> assets() const { return assets_.span(); }
    std::span<const std::string_view> asset_files(const SchemaAsset& asset) const;
    std::span<const SchemaRef> refs(const SchemaField& field) const;
    std::span<const std::string_view> ref_words(const SchemaRef& ref) const;
    const SchemaAsset* find_asset(std::string_view name) const;
    std::span<const u32> bases(const SchemaClass& cls) const;  // class indices, file order
    // Every base reachable from `cls`, depth-first in declaration order, each
    // once (the order find_field() searches after the class's own fields).
    std::span<const u32> ancestors(const SchemaClass& cls) const;
    const SchemaClass& class_at(u32 index) const { return classes_[index]; }

    // Class by exact name (nullptr if none).
    const SchemaClass* find_class(std::string_view name) const;
    // Field `key` of `cls`: its own fields first, then its bases depth-first in
    // declaration order (the first definition found wins). nullptr if none.
    const SchemaField* find_field(const SchemaClass& cls, std::string_view key) const;
    // spawnflags bits declared by `cls` and its bases.
    u32 flag_mask(const SchemaClass& cls) const;
    // Calls fn(field) for every field of `cls` including inherited ones, in
    // the order find_field() resolves them (a name is reported once).
    template <typename Fn>
    void for_each_field(const SchemaClass& cls, Fn&& fn) const {
        Array<std::string_view> seen(MemTag::Temp);
        visit_fields(cls, seen, fn);
    }

private:
    template <typename Fn>
    void visit_fields(const SchemaClass& cls, Array<std::string_view>& seen, Fn& fn) const {
        visit_own_fields(cls, seen, fn);
        for (const u32 a : ancestors(cls)) visit_own_fields(classes_[a], seen, fn);
    }
    template <typename Fn>
    void visit_own_fields(const SchemaClass& cls, Array<std::string_view>& seen, Fn& fn) const {
        for (const SchemaField& f : fields(cls)) {
            bool dup = false;
            for (std::string_view s : seen) dup = dup || s == f.name;
            if (dup) continue;
            seen.push_back(f.name);
            fn(f);
        }
    }

    friend class EntitySchemaParser;
    GdfDocument doc_;
    Array<SchemaClass> classes_;
    Array<SchemaField> fields_;
    Array<SchemaChoice> choices_;
    Array<SchemaFlag> flags_;
    Array<u32> bases_;
    Array<u32> ancestors_;
    Array<std::string_view> notes_;
    Array<SchemaAsset> assets_;
    Array<std::string_view> asset_files_;
    Array<SchemaRef> refs_;
    Array<std::string_view> ref_words_;
};

// ---- Validation ------------------------------------------------------------------

// The entities of one map, in any representation (.map source, .gbsp entity
// lump): key/value pairs in file order, duplicates kept.
class EntitySource {
public:
    virtual ~EntitySource() = default;
    virtual u32 entity_count() const = 0;
    virtual u32 pair_count(u32 entity) const = 0;
    virtual std::string_view key(u32 entity, u32 pair) const = 0;
    virtual std::string_view value(u32 entity, u32 pair) const = 0;
    // 1-based source line of the entity, 0 if unknown.
    virtual u32 line(u32 entity) const {
        (void)entity;
        return 0;
    }

protected:
    EntitySource() = default;
    EntitySource(const EntitySource&) = default;
    EntitySource& operator=(const EntitySource&) = default;
    EntitySource(EntitySource&&) = default;
    EntitySource& operator=(EntitySource&&) = default;
};

enum class SchemaSeverity : u8 { Warning, Error };

struct SchemaDiagnostic {
    SchemaSeverity severity = SchemaSeverity::Error;
    u32 entity = 0;              // index in the source
    u32 line = 0;                // EntitySource::line (0 = unknown)
    std::string_view classname;  // view into the source ("" if missing)
    std::string_view key;        // offending key ("" for entity-level findings)
    char message[192] = {};
};

struct SchemaValidation {
    u32 errors = 0;
    u32 warnings = 0;
    bool ok() const { return errors == 0; }
};

using SchemaDiagnosticFn = void (*)(const SchemaDiagnostic& diagnostic, void* user);

// Checks every entity of `source` against `schema` (rules in the file
// comment) and reports each finding through `fn` (may be nullptr), in entity
// order. Deterministic: the same input reports the same findings.
SchemaValidation entity_schema_validate(const EntitySchema& schema, const EntitySource& source, SchemaDiagnosticFn fn,
                                        void* user);

// Checks one value against a field's type, choices and range. Returns false
// for a type/choice error (message in `why`); sets *out_of_range for a value
// outside min/max (a warning). Used by the validator and by the schema
// loader for defaults.
bool entity_schema_check_value(const EntitySchema& schema, const SchemaField& field, std::string_view value, char* why,
                               usize why_cap, bool* out_of_range);

}  // namespace grim
