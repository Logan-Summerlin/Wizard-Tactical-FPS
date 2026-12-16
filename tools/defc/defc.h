// defc: the definition compiler (ADR-0016, docs/design/entity-schema.md).
// Turns the typed definitions of a project into the files other programs
// read, and checks them, so editors, docs, CI and the runtime share one
// source of truth:
//
//   defc check <entities.gdf>                         parse and check the schema
//   defc fgd <entities.gdf> -o <out.fgd> [--check]    TrenchBroom FGD
//   defc catalogue <entities.gdf> -o <out.md> [--check]
//                                                     Markdown entity catalogue
//   defc manifest <game.gdf> [--id <project>]         check a project manifest
//   defc defs <defschema.gdf> <definitions.gdf>... [--werror] [--content <dir>]
//                                                     typed checks of definition files
//                                                     (defs_check.h); --content also checks
//                                                     that every referenced asset exists
//
// --check compares with the existing output instead of writing it and fails
// (exit 1, "stale: ...") when they differ: CI runs it through
// `python3 tools/dev.py validate`. Generated files name their source path as
// given on the command line, so run defc from the repository root.
//
// Map validation against the schema lives in grimc (`grimc entities`), which
// owns the .map parser. Exit codes: 0 success, 1 failure, 2 usage.
#pragma once

#include <ostream>
#include <string>

#include "engine/core/entity_schema.h"

namespace defc {

inline constexpr int kExitOk = 0;
inline constexpr int kExitError = 1;
inline constexpr int kExitUsage = 2;

// FGD text for every non-hidden class and field of `schema`. `source` is
// the schema path written into the header.
std::string fgd_text(const grim::EntitySchema& schema, const std::string& source);

// Markdown catalogue of every class (hidden ones marked), with inherited
// fields resolved.
std::string catalogue_text(const grim::EntitySchema& schema, const std::string& source);

// Command-line entry point (main.cpp forwards argv).
int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err);

}  // namespace defc
