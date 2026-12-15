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
#pragma once

#include <ostream>
#include <string_view>

#include "engine/core/entity_schema.h"
#include "engine/core/gdf.h"

namespace defc {

struct DefsCheckResult {
    grim::u32 statements = 0;  // top-level statements checked
    grim::u32 errors = 0;
    grim::u32 warnings = 0;
};

// Checks the parsed definition file `doc` (named `source` in diagnostics:
// "<source>:<line>: error: <type> <name>: <block>: <key>: <message>").
DefsCheckResult defs_check(const grim::EntitySchema& schema, const grim::GdfDocument& doc, std::string_view source,
                           std::ostream& diag);

}  // namespace defc
