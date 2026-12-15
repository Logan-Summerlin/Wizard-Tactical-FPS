// Regression tests for defects the game protocol fuzz targets found
// (tests/fuzz/{netproto,snapshot}_fuzz.cpp; the minimised inputs are in
// tests/fuzz/regressions/<target>/).
#include <doctest.h>

#include <memory>

#include "game/shared/move_vars.h"
#include "game/shared/net_protocol.h"

using namespace game;

namespace {

// Every field within its documented range and fall_fatal > fall_safe.
void check_sane(const MoveVars& v) {
    const MoveVarInfo* infos = move_var_infos();
    for (u32 i = 0; i < kMoveVarCount; ++i) {
        CAPTURE(infos[i].cvar);
        const f32 x = move_var_get(v, i);
        CHECK(x >= infos[i].min_value);
        CHECK(x <= infos[i].max_value);
    }
    CHECK(v.fall_fatal > v.fall_safe);
    MoveVars again = v;
    CHECK_FALSE(move_vars_sanitize(again));  // idempotent
}

}  // namespace

// fall_safe at the top of its range: the cross-field rule set fall_fatal to
// fall_safe + 1 = 100001, above sv_fall_fatal's maximum (100000), so a hostile
// server's gamestate/snapshot MoveVars decoded out of range and sanitising them
// again was not a no-op (tests/fuzz/regressions/{netproto,snapshot}/
// movevars_fall_safe_max_fatal_out_of_range).
TEST_CASE("fuzz regression: move_vars_sanitize keeps fall_fatal in range when fall_safe is at its maximum") {
    MoveVars v;
    v.fall_safe = 1e9f;
    v.fall_fatal = 5.0f;
    CHECK(move_vars_sanitize(v));
    check_sane(v);

    MoveVars top;
    top.fall_safe = 100000.0f;
    top.fall_fatal = 100000.0f;
    CHECK(move_vars_sanitize(top));
    check_sane(top);

    // Through the gamestate codec, as a client receives it.
    auto info = std::make_unique<NetGamestateInfo>();
    info->gamestate_id = 1;
    info->map_name.assign("m");
    info->move_vars.fall_safe = 1e9f;
    info->move_vars.fall_fatal = 5.0f;
    auto cs = std::make_unique<ConfigStrings>();
    auto baselines = std::make_unique<NetBaselines>();
    baselines->clear();
    auto buf = std::make_unique<u8[]>(4096);
    const u32 n = net_write_gamestate(*info, *cs, *baselines, buf.get(), 4096);
    REQUIRE(n > 0);
    auto out = std::make_unique<NetGamestateInfo>();
    REQUIRE(net_read_gamestate(buf.get(), n, out.get(), cs.get(), baselines.get()));
    check_sane(out->move_vars);
}
