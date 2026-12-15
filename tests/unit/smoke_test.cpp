// The smallest possible test: it shows that the unit test executable builds, links doctest and runs.
#include <doctest.h>

TEST_CASE("build smoke test") { CHECK(1 + 1 == 2); }
