// defc defs: typed checks of definition files (items, effects, materials ...)
// against a schema in the entity-schema format (MVP M2; PROJECT_PLAN 10.6;
// docs/design/entity-schema.md section 7). The tool knows no game: the
// project's schema names the statements of its definition files.
//
//   * a top-level statement `<type> <name> { ... }` is checked against the
//     schema class `<type>`;
//   * a block `<key> { ... }` inside class C against `C__<key>`, else
//     `B__<key>` for each base B of C in find_field order (so blocks shared by
//     several parents are declared once on a base);
//   * a value statement `<key> v ...` or `<key> [ ... ]` against field `key`
//     of the class: every value and list item with
//     grim::entity_schema_check_value (type, choices, range);
//   * required fields must be present in every block of their class.
//
// Unknown statements, blocks and keys, a statement without a value, and type
// or choice errors are errors; values out of range are warnings.
//
// With an AssetIndex (`defc defs --content <dir>`), every value of a field
// that `refers` to an asset kind must name an existing asset: its `file`
// patterns all exist under the content directory, or its `defined_in` GDF file
// has the top-level statement `<statement> <value>`. A missing asset is an
// error ("... viewmodel: no model 'models/viewmodels/v_axe' (content/models/viewmodels/v_axe.gltf)").
#pragma once

#include <map>
#include <ostream>
#include <set>
#include <string>
#include <string_view>

#include "engine/core/entity_schema.h"
#include "engine/core/gdf.h"

namespace defc {

struct DefsCheckResult {
    grim::u32 statements = 0;  // top-level statements checked
    grim::u32 errors = 0;
    grim::u32 warnings = 0;
    grim::u32 references = 0;  // asset references checked (with an AssetIndex)
};

// The assets of a content directory, as the schema's `asset` kinds describe
// them. GDF files named by `defined_in` are read once, on first use.
class AssetIndex {
public:
    explicit AssetIndex(std::string content_dir);

    // "" when `value` names an existing asset of kind `asset`, else what is
    // missing ("content/models/v_axe.gltf", "no sound 'x' in content/sounds/sounds.gdf").
    std::string missing(const grim::EntitySchema& schema, const grim::SchemaAsset& asset, std::string_view value);

private:
    const std::set<std::string>& defined(std::string_view gdf, std::string_view statement);

    std::string dir_;
    std::map<std::string, std::set<std::string>> defined_;  // "<gdf>\n<statement>" -> values
};

// Checks the parsed definition file `doc` (named `source` in diagnostics:
// "<source>:<line>: error: <type> <name>: <block>: <key>: <message>").
// `assets` (may be null) turns on the reference checks.
DefsCheckResult defs_check(const grim::EntitySchema& schema, const grim::GdfDocument& doc, std::string_view source,
                           std::ostream& diag, AssetIndex* assets = nullptr);

}  // namespace defc
