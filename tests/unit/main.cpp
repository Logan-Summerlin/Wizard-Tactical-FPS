// grim_tests entry point (doctest).
//
// Extra flag handled here and stripped before doctest sees the arguments:
//   --update-goldens   rewrite golden expectation files instead of comparing
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#include <cstring>
#include <vector>

#include "test_support.h"

namespace grim_test {
bool g_update_goldens = false;
}

int main(int argc, char** argv) {
    std::vector<char*> args;
    for (int i = 0; i < argc; ++i) {
        if (std::strcmp(argv[i], "--update-goldens") == 0) {
            grim_test::g_update_goldens = true;
            continue;
        }
        args.push_back(argv[i]);
    }
    doctest::Context context;
    context.applyCommandLine(static_cast<int>(args.size()), args.data());
    return context.run();
}
