// defc: the definition compiler.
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
