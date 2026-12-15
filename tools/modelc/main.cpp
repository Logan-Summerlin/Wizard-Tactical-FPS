// modelc: glTF 2.0 + .gqc sidecar -> .gmdl. See tools/modelc/modelc.h and
// docs/design/content-tools.md.
#include <exception>
#include <iostream>

#include "engine/core/log.h"
#include "tools/modelc/modelc.h"

int main(int argc, char** argv) {
    grim::log_set_colors(false);
    try {
        const int code = modelc::run(argc, argv, std::cout, std::cerr);
        std::cout.flush();
        return code;
    } catch (const std::exception& e) {
        std::cerr << "modelc: " << e.what() << "\n";
        return modelc::kExitError;
    }
}
