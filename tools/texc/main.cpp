// texc: PNG / TGA -> .gtex. See tools/texc/texc.h and docs/design/content-tools.md.
#include <exception>
#include <iostream>

#include "tools/texc/texc.h"

int main(int argc, char** argv) {
    try {
        const int code = texc::run(argc, argv, std::cout, std::cerr);
        std::cout.flush();
        return code;
    } catch (const std::exception& e) {
        std::cerr << "texc: " << e.what() << "\n";
        return texc::kExitError;
    }
}
