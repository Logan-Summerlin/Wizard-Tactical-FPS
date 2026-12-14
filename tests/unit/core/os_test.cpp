// Tests for the OS shims in engine/core/os.h that have portable behaviour.
#include <doctest.h>

#include <atomic>
#include <ctime>
#include <thread>

#include "engine/core/os.h"

using namespace grim;

TEST_CASE("os_local_time converts like localtime into caller storage") {
    std::tm tm{};
    REQUIRE(detail::os_local_time(std::time_t{0}, &tm));
    // The epoch is 1970-01-01 00:00 UTC; any time zone (UTC-12 .. UTC+14)
    // lands on 1969-12-31 or 1970-01-01.
    CHECK((tm.tm_year == 69 || tm.tm_year == 70));
    CHECK((tm.tm_mon == 0 || tm.tm_mon == 11));
    CHECK_FALSE(detail::os_local_time(std::time_t{0}, nullptr));
}

TEST_CASE("os_local_time results do not share a static buffer across threads") {
    // std::localtime returns a pointer to one static tm, so concurrent callers
    // overwrite each other (the reason log_open_file uses os_local_time).
    // Two threads convert different instants many times; each must always
    // see its own day of the year.
    constexpr std::time_t kA = 86400 * 10 + 43200;   // 1970-01-11 12:00 UTC
    constexpr std::time_t kB = 86400 * 200 + 43200;  // 1970-07-20 12:00 UTC
    std::tm ref_a{}, ref_b{};
    REQUIRE(detail::os_local_time(kA, &ref_a));
    REQUIRE(detail::os_local_time(kB, &ref_b));
    REQUIRE(ref_a.tm_yday != ref_b.tm_yday);
    std::atomic<int> mismatches{0};
    auto worker = [&](std::time_t t, int yday) {
        for (int i = 0; i < 2000; ++i) {
            std::tm tm{};
            if (!detail::os_local_time(t, &tm) || tm.tm_yday != yday) mismatches.fetch_add(1);
        }
    };
    std::thread a(worker, kA, ref_a.tm_yday);
    std::thread b(worker, kB, ref_b.tm_yday);
    a.join();
    b.join();
    CHECK(mismatches.load() == 0);
}
