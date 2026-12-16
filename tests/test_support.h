// Shared helpers for grim_tests / grim_client_tests.
#pragma once

#include <cstdio>
#include <string>

namespace grim_test {

// Set by --update-goldens (tests/unit/main.cpp).
extern bool g_update_goldens;

// Absolute path of a file in the repository / test data directory.
inline std::string source_path(const char* rel) { return std::string(GRIM_SOURCE_DIR) + "/" + rel; }
inline std::string data_path(const char* rel) { return std::string(GRIM_TEST_DATA_DIR) + "/" + rel; }

// The whole text of a file in the repository ("" when it cannot be read).
inline std::string read_source_text(const char* rel) {
    std::string out;
    std::FILE* f = std::fopen(source_path(rel).c_str(), "rb");
    if (!f) return out;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) out.append(buf, n);
    std::fclose(f);
    return out;
}

}  // namespace grim_test
