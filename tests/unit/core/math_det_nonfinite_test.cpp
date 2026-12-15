// Regression test: det_sin / det_cos / det_sincos with NaN and +-infinity.
// The range reduction converted the NaN quadrant index to an integer, which
// is undefined behaviour (found by Clang's UBSan float-cast-overflow check in
// the linux-fuzz build; GCC's -fsanitize=undefined does not include it). The
// contract (math_scalar.h) is "NaN in -> NaN out"; infinities give NaN too.
#include <doctest.h>

#include <cmath>
#include <limits>

#include "engine/core/math.h"

using namespace grim;

TEST_CASE("deterministic trigonometry: non-finite inputs give NaN without undefined behaviour") {
    const f32 inputs[] = {std::numeric_limits<f32>::quiet_NaN(), -std::numeric_limits<f32>::quiet_NaN(),
                          std::numeric_limits<f32>::infinity(), -std::numeric_limits<f32>::infinity()};
    for (const f32 x : inputs) {
        CHECK(std::isnan(det_sin(x)));
        CHECK(std::isnan(det_cos(x)));
        f32 s = 0.0f, c = 0.0f;
        det_sincos(x, &s, &c);
        CHECK(std::isnan(s));
        CHECK(std::isnan(c));
    }
    // Finite arguments around the reduction thresholds are unaffected.
    CHECK(det_sin(1.0e6f) == det_sin(1.0e6f));
    CHECK(std::isfinite(det_sin(1.0e7f)));
    CHECK(std::isfinite(det_cos(-3.4e38f)));
}
