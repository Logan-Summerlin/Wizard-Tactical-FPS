// Tests for engine/core/cvar.h.
#include <doctest.h>

#include <string>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/string_util.h"

using namespace grim;

namespace {

Cvar test_gravity("test_gravity", "800", CVAR_REPLICATED | CVAR_SERVER, "Test gravity", 0.0f, 10000.0f);
Cvar test_name("test_name", "Player", CVAR_ARCHIVE | CVAR_USERINFO, "Test player name");
Cvar test_readonly("test_readonly", "1.0", CVAR_READONLY, "Test read-only version");
Cvar test_cheat("test_cheat", "0", CVAR_CHEAT, "Test cheat cvar");
Cvar test_sensitivity("test_sensitivity", "2.0", CVAR_ARCHIVE, "Test sensitivity", 0.01f, 100.0f);
Cvar test_preset("test_preset", "auto", CVAR_ARCHIVE, "Test preset (string values)");
Cvar test_bool("test_bool", "true", CVAR_NONE, "Test boolean text");

int g_change_count = 0;
void on_change(Cvar& c) {
    GRIM_UNUSED(c);
    ++g_change_count;
}

}  // namespace

TEST_CASE("cvars register statically and are found case-insensitively") {
    CHECK(cvar_find("test_gravity") == &test_gravity);
    CHECK(cvar_find("TEST_Gravity") == &test_gravity);
    CHECK(cvar_find("no_such_cvar") == nullptr);
    CHECK(cvar_find("developer") == &developer);
    CHECK(cvar_count() > 5);
    CHECK(std::string(test_gravity.help()) == "Test gravity");
    CHECK(test_gravity.has_flag(CVAR_REPLICATED));
}

TEST_CASE("cvar values parse once into cached numeric forms") {
    CHECK(test_gravity.f() == 800.0f);
    CHECK(test_gravity.i() == 800);
    CHECK(test_gravity.b());
    CHECK(test_gravity.is_numeric());
    CHECK(test_gravity.is_default());

    test_gravity.set("1.5");
    CHECK(test_gravity.f() == 1.5f);
    CHECK(test_gravity.i() == 1);
    CHECK_FALSE(test_gravity.is_default());

    test_preset.set("classic");
    CHECK_FALSE(test_preset.is_numeric());
    CHECK(test_preset.f() == 0.0f);
    CHECK(std::string(test_preset.str()) == "classic");
    CHECK(test_bool.b());  // "true" text
    test_bool.set("off");
    CHECK_FALSE(test_bool.b());

    test_gravity.set_i(640);
    CHECK(std::string(test_gravity.str()) == "640");
    test_gravity.set_f(0.1f);
    CHECK(std::string(test_gravity.str()) == "0.1");
    CHECK(test_gravity.f() == 0.1f);
    test_gravity.reset();
    CHECK(test_gravity.is_default());
    test_preset.reset();
    test_bool.reset();
}

TEST_CASE("numeric cvars clamp to their range") {
    test_sensitivity.set("1000");
    CHECK(test_sensitivity.f() == 100.0f);
    CHECK(std::string(test_sensitivity.str()) == "100");
    test_sensitivity.set("-5");
    CHECK(test_sensitivity.f() == 0.01f);
    test_sensitivity.set("abc");  // non-numeric text is stored as-is
    CHECK(test_sensitivity.f() == 0.0f);
    test_sensitivity.reset();
    CHECK(test_sensitivity.f() == 2.0f);
    CHECK(test_sensitivity.has_range());
    CHECK_FALSE(test_name.has_range());
}

TEST_CASE("cvar change callbacks and modification counts") {
    g_change_count = 0;
    test_name.set_on_change(on_change);
    const u32 before = test_name.modified_count();
    test_name.set("Merlin");
    test_name.set("Merlin");  // unchanged: no callback
    test_name.set("Morgana");
    CHECK(g_change_count == 2);
    CHECK(test_name.modified_count() == before + 2);
    test_name.set_on_change(nullptr);
    test_name.reset();
}

TEST_CASE("cvar_set enforces READONLY, CHEAT, REPLICATED and Server rules") {
    grim_test::LogCapture log;
    CHECK_FALSE(cvar_set("test_readonly", "2", CvarSource::Console));
    CHECK(test_readonly.f() == 1.0f);
    CHECK(log.contains("read-only"));
    CHECK(cvar_set("test_readonly", "2", CvarSource::Code));
    CHECK(test_readonly.f() == 2.0f);
    test_readonly.reset();

    cvar_set_cheats_allowed(false);
    CHECK_FALSE(cvar_set("test_cheat", "1", CvarSource::Console));
    CHECK_FALSE(cvar_set("test_cheat", "1", CvarSource::Config));
    CHECK(test_cheat.i() == 0);
    cvar_set_cheats_allowed(true);
    CHECK(cvar_set("test_cheat", "1", CvarSource::Console));
    CHECK(test_cheat.i() == 1);
    cvar_set_cheats_allowed(false);  // turning cheats off resets cheat cvars
    CHECK(test_cheat.i() == 0);

    // The server may only set replicated cvars.
    CHECK(cvar_set("test_gravity", "600", CvarSource::Server));
    CHECK(test_gravity.f() == 600.0f);
    CHECK_FALSE(cvar_set("test_name", "Hacked", CvarSource::Server));
    CHECK(std::string(test_name.str()) == "Player");

    // While connected, local sources cannot change replicated cvars.
    cvar_set_replicated_locked(true);
    CHECK_FALSE(cvar_set("test_gravity", "100", CvarSource::Console));
    CHECK(cvar_set("test_gravity", "700", CvarSource::Server));
    cvar_set_replicated_locked(false);
    CHECK(cvar_set("test_gravity", "800", CvarSource::Console));
}

TEST_CASE("unknown cvars become user cvars from console and config only") {
    grim_test::LogCapture log;
    CHECK(cvar_find("test_user_var") == nullptr);
    CHECK_FALSE(cvar_set("test_user_var", "5", CvarSource::Server));
    CHECK_FALSE(cvar_set("test_user_var", "5", CvarSource::Code));
    CHECK(cvar_find("test_user_var") == nullptr);
    CHECK(cvar_set("test_user_var", "5", CvarSource::Console));
    Cvar* user = cvar_find("test_user_var");
    REQUIRE(user != nullptr);
    CHECK(user->has_flag(CVAR_USER_CREATED));
    CHECK(user->i() == 5);
    CHECK(cvar_set("TEST_USER_VAR", "6", CvarSource::Config));
    CHECK(user->i() == 6);
    CHECK(cvar_create_user("bad name", "1") == nullptr);
    CHECK(cvar_create_user("echo", "1") == nullptr);  // command name
    CHECK_FALSE(cvar_is_valid_name("9lives"));
    CHECK(cvar_is_valid_name("+jump"));
    CHECK(cvar_is_valid_name("r_dlights_max"));
}

TEST_CASE("cvar_write_archive writes changed ARCHIVE cvars sorted") {
    test_name.set("Say \"hi\"");
    test_sensitivity.set("3.5");
    Cvar* user = cvar_create_user("test_archived_user", "abc", CVAR_ARCHIVE);
    REQUIRE(user);
    TextBuilder out;
    cvar_write_archive(out);
    const std::string text = out.c_str();
    CHECK(text.find("seta test_name \"Say 'hi'\"\n") != std::string::npos);
    CHECK(text.find("seta test_sensitivity \"3.5\"\n") != std::string::npos);
    CHECK(text.find("seta test_archived_user \"abc\"\n") != std::string::npos);
    CHECK(text.find("test_preset") == std::string::npos);   // default value
    CHECK(text.find("test_gravity") == std::string::npos);  // not ARCHIVE
    CHECK(text.find("test_name") < text.find("test_sensitivity"));
    test_name.reset();
    test_sensitivity.reset();
}

TEST_CASE("cvar_write_archive compares with the baseline a defaults config set") {
    test_sensitivity.set("4");  // what a game's default.cfg sets
    cvar_set_archive_baseline(true);
    CHECK(test_sensitivity.is_baseline());
    {
        TextBuilder out;
        cvar_write_archive(out);
        CHECK(std::string(out.c_str()).find("test_sensitivity") == std::string::npos);
    }
    test_sensitivity.reset();  // the user chose the registered default: it must be saved
    CHECK_FALSE(test_sensitivity.is_baseline());
    {
        TextBuilder out;
        cvar_write_archive(out);
        CHECK(
            std::string(out.c_str()).find("seta test_sensitivity \"" + std::string(test_sensitivity.view()) + "\"\n") !=
            std::string::npos);
    }
    cvar_set_archive_baseline(false);  // back to the registered defaults
    CHECK(test_sensitivity.is_baseline());
    TextBuilder out;
    cvar_write_archive(out);
    CHECK(std::string(out.c_str()).find("test_sensitivity") == std::string::npos);
}

TEST_CASE("locally scoped cvars unregister on destruction") {
    {
        Cvar scoped("test_scoped", "1", CVAR_NONE, "scoped");
        CHECK(cvar_find("test_scoped") == &scoped);
    }
    CHECK(cvar_find("test_scoped") == nullptr);
    // Duplicate registration is refused (the first definition wins).
    grim_test::LogCapture log;
    Cvar duplicate("test_gravity", "1", CVAR_NONE, "dup");
    CHECK(cvar_find("test_gravity") == &test_gravity);
    CHECK(log.contains("registered twice"));
}

TEST_CASE("cvar_reset_all and for_each") {
    test_preset.set("high");
    int seen = 0;
    cvar_for_each([&](Cvar& c) {
        if (str_starts_with(c.name(), "test_")) ++seen;
    });
    CHECK(seen >= 7);
    cvar_reset_all();
    CHECK(std::string(test_preset.str()) == "auto");
}
