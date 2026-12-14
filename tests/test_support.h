// Shared helpers for grim_tests / grim_client_tests.
#pragma once

#include <string>

namespace grim_test {

// Set by --update-goldens (tests/unit/main.cpp).
extern bool g_update_goldens;

// Absolute path of a file in the repository / test data directory.
inline std::string source_path(const char* rel) { return std::string(GRIM_SOURCE_DIR) + "/" + rel; }
inline std::string data_path(const char* rel) { return std::string(GRIM_TEST_DATA_DIR) + "/" + rel; }

}  // namespace grim_test
