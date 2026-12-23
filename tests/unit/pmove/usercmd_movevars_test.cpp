// UserCmd quantisation and validation, MoveVars and the server's movement cvars.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>

#include "engine/core/cvar.h"
#include "engine/core/math.h"
#include "game/server/sv_movevars.h"
#include "game/shared/move_vars.h"
#include "game/shared/usercmd.h"

using namespace game;

TEST_CASE("usercmd: layout and angle quantisation") {
    static_assert(sizeof(UserCmd) == 20);
    UserCmd c;
    usercmd_set_angles(c, grim::Angles(-30.0f, 123.4f, 0.0f));
    CHECK(usercmd_pitch(c) == doctest::Approx(-30.0f).epsilon(1e-4));
    CHECK(usercmd_yaw(c) == doctest::Approx(123.4f).epsilon(1e-4));
    // Quantisation step is 360/65536 degrees; values are stable on re-quantising.
    const grim::Angles a = usercmd_angles(c);
    UserCmd d;
    usercmd_set_angles(d, a);
    CHECK(d.pitch == c.pitch);
    CHECK(d.yaw == c.yaw);
    // Yaw wraps, pitch clamps to +-89.
    usercmd_set_angles(c, grim::Angles(120.0f, -90.0f, 0.0f));
    CHECK(usercmd_pitch(c) == doctest::Approx(89.0f).epsilon(1e-3));
    CHECK(usercmd_yaw(c) == doctest::Approx(270.0f).epsilon(1e-4));
    usercmd_set_angles(c, grim::Angles(-400.0f, 720.0f, 0.0f));  // -400 == -40 mod 360
    CHECK(usercmd_pitch(c) == doctest::Approx(-40.0f).epsilon(1e-3));
    CHECK(usercmd_yaw(c) == doctest::Approx(0.0f).epsilon(1e-4));
    // NaN pitch is treated as level.
    usercmd_set_angles(c, grim::Angles(std::nanf(""), 10.0f, 0.0f));
    CHECK(usercmd_pitch(c) == 0.0f);
}

TEST_CASE("usercmd: sanitize hostile values, equality and hash") {
    UserCmd c;
    c.forward = -128;
    c.side = 127;
    c.up = -128;
    c.buttons = 0xFFFF;
    c.pitch = grim::angle_to_u16(120.0f);  // looking "down" past the clamp
    CHECK(usercmd_sanitize(c));
    CHECK(c.forward == -127);
    CHECK(c.side == 127);
    CHECK(c.up == -127);
    CHECK(c.buttons == kButtonMaskValid);
    CHECK(usercmd_pitch(c) <= kMaxPitch + 0.01f);
    CHECK_FALSE(usercmd_sanitize(c));  // idempotent

    UserCmd a, b;
    a.command_number = b.command_number = 7;
    a.buttons = b.buttons = kButtonJump | kButtonDuck;
    CHECK(a == b);
    CHECK(usercmd_hash(a) == usercmd_hash(b));
    b.fire_fraction = 200;
    CHECK(a != b);
    CHECK(usercmd_hash(a) != usercmd_hash(b));
}

TEST_CASE("movevars: the shipped defaults") {
    const MoveVars v;
    CHECK(v.gravity == 800.0f);
    CHECK(v.maxspeed == 320.0f);
    CHECK(v.accelerate == 5.5f);
    CHECK(v.airaccelerate == 12.0f);
    CHECK(v.air_wishcap == 30.0f);
    CHECK(v.friction == 5.0f);
    CHECK(v.stopspeed == 80.0f);
    CHECK(v.stepsize == 18.0f);
    CHECK(v.jump_impulse == 268.3f);
    CHECK(v.walk_scale == 0.52f);
    CHECK(v.duck_scale == 0.34f);
    CHECK(v.duck_time == 0.25f);
    CHECK(v.bhop_cap == 1.20f);
    CHECK(v.landing_penalty == 1u);
    CHECK(v.autobunnyhop == 0u);
    CHECK(v.edgefriction == 2.0f);
    CHECK(v.fall_safe == 580.0f);
    CHECK(v.fall_fatal == 1024.0f);
    CHECK(v.tagging == 0.55f);
    CHECK(v.accelerate_min_speed == 120.0f);
    CHECK(v.landing_time == 0.5f);
    CHECK(v.landing_slow == 0.80f);
    CHECK(v.ladder_speed == 200.0f);
    CHECK(v.maxvelocity == 3500.0f);
}

TEST_CASE("movevars: info table, hash, sanitize") {
    const MoveVarInfo* infos = move_var_infos();
    const MoveVars defaults;
    for (u32 i = 0; i < kMoveVarCount; ++i) {
        CAPTURE(std::string(infos[i].cvar));
        CHECK(std::strncmp(infos[i].cvar, "sv_", 3) == 0);
        CHECK(grim::cvar_is_valid_name(infos[i].cvar));
        // Default text parses to the struct default.
        const f32 parsed = std::strtof(infos[i].default_text, nullptr);
        CHECK(parsed == move_var_get(defaults, i));
        CHECK(parsed >= infos[i].min_value);
        CHECK(parsed <= infos[i].max_value);
        for (u32 j = 0; j < i; ++j) CHECK(std::strcmp(infos[i].cvar, infos[j].cvar) != 0);
    }
    const u64 h0 = move_vars_hash(defaults);
    MoveVars v;
    CHECK(move_vars_hash(v) == h0);
    CHECK(move_vars_equal(v, defaults));
    v.bhop_cap = 0.0f;
    CHECK(move_vars_hash(v) != h0);
    CHECK_FALSE(move_vars_equal(v, defaults));
    // Every field takes part in the hash.
    for (u32 i = 0; i < kMoveVarCount; ++i) {
        MoveVars w;
        move_var_set(w, i, move_var_get(w, i) + 1.0f);
        CHECK(move_vars_hash(w) != h0);
    }
    // Sanitize: NaN -> default, out of range -> clamped, switches 0/1.
    MoveVars bad;
    bad.gravity = std::nanf("");
    bad.duck_time = 0.0f;
    bad.landing_penalty = 7;
    bad.walk_scale = -3.0f;
    bad.fall_fatal = 10.0f;
    CHECK(move_vars_sanitize(bad));
    CHECK(bad.gravity == 800.0f);
    CHECK(bad.duck_time > 0.0f);
    CHECK(bad.landing_penalty == 1u);
    CHECK(bad.walk_scale == 0.0f);
    CHECK(bad.fall_fatal > bad.fall_safe);
    CHECK_FALSE(move_vars_sanitize(bad));  // idempotent
    // fall_safe at the top of its range must not push fall_fatal above its own maximum.
    for (const f32 fatal : {5.0f, 100000.0f}) {
        MoveVars top;
        top.fall_safe = 1e9f;
        top.fall_fatal = fatal;
        CHECK(move_vars_sanitize(top));
        CHECK(top.fall_fatal > top.fall_safe);
        CHECK(top.fall_fatal <= 100000.0f);
        CHECK_FALSE(move_vars_sanitize(top));
    }
}

TEST_CASE("sv_movevars: replicated cvars build MoveVars") {
    sv_movevars_reset();
    CHECK(move_vars_equal(sv_move_vars(), MoveVars{}));
    for (u32 i = 0; i < kMoveVarCount; ++i) {
        grim::Cvar* c = sv_movevar_cvar(i);
        REQUIRE(c != nullptr);
        CHECK(c->has_flag(grim::CVAR_REPLICATED));
        CHECK(grim::cvar_find(c->name()) == c);
    }
    CHECK(sv_movevar_cvar(kMoveVarCount) == nullptr);
    const u32 mod0 = sv_movevars_modified_count();
    REQUIRE(grim::cvar_set("sv_bhop_cap", "0", grim::CvarSource::Console));
    REQUIRE(grim::cvar_set("sv_autobunnyhop", "1", grim::CvarSource::Server));
    REQUIRE(grim::cvar_set("sv_gravity", "600", grim::CvarSource::Config));
    const MoveVars v = sv_move_vars();
    CHECK(v.bhop_cap == 0.0f);
    CHECK(v.autobunnyhop == 1u);
    CHECK(v.gravity == 600.0f);
    CHECK(sv_movevars_modified_count() > mod0);
    // Ranges clamp hostile values.
    REQUIRE(grim::cvar_set("sv_duck_time", "-5", grim::CvarSource::Console));
    CHECK(sv_move_vars().duck_time > 0.0f);
    sv_movevars_reset();
    CHECK(move_vars_hash(sv_move_vars()) == move_vars_hash(MoveVars{}));
}
