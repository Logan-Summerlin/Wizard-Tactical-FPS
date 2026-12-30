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

std::string archive() {
    TextBuilder out;
    cvar_write_archive(out);
    return out.c_str();
}

bool archived(const char* line) { return archive().find(line) != std::string::npos; }

}  // namespace

TEST_CASE("cvars register once, unregister on destruction and are found case-insensitively") {
    grim_test::LogCapture log;
    CHECK(cvar_find("TEST_Gravity") == &test_gravity);
    CHECK(cvar_find("no_such_cvar") == nullptr);
    CHECK(std::string(test_gravity.help()) == "Test gravity");
    CHECK(test_gravity.has_flag(CVAR_REPLICATED));
    {
        Cvar scoped("test_scoped", "1", CVAR_NONE, "scoped");
        CHECK(cvar_find("test_scoped") == &scoped);
    }
    CHECK(cvar_find("test_scoped") == nullptr);
    Cvar duplicate("test_gravity", "1", CVAR_NONE, "dup");  // the first definition wins
    CHECK(cvar_find("test_gravity") == &test_gravity);
    CHECK(log.contains("registered twice"));
}

TEST_CASE("cvar values parse once into cached numeric forms") {
    CHECK(test_gravity.f() == 800.0f);
    CHECK(test_gravity.i() == 800);
    CHECK(test_gravity.b());
    CHECK(test_gravity.is_default());
    test_gravity.set("1.5");
    CHECK(test_gravity.f() == 1.5f);
    CHECK(test_gravity.i() == 1);
    CHECK_FALSE(test_gravity.is_default());
    test_gravity.set_i(640);
    CHECK(std::string(test_gravity.str()) == "640");
    test_gravity.reset();
    CHECK(test_gravity.is_default());

    test_preset.set("classic");
    CHECK_FALSE(test_preset.is_numeric());
    CHECK(test_preset.f() == 0.0f);
    CHECK(std::string(test_preset.str()) == "classic");
    test_preset.reset();
    CHECK(test_bool.b());  // "true" text
    test_bool.set("off");
    CHECK_FALSE(test_bool.b());
    test_bool.reset();
}

TEST_CASE("numeric cvars clamp to their range") {
    test_sensitivity.set("1000");
    CHECK(std::string(test_sensitivity.str()) == "100");
    test_sensitivity.set("-5");
    CHECK(test_sensitivity.f() == 0.01f);
    // Text is refused, a decimal comma too: as 0 it would lie below the range, and be saved.
    test_sensitivity.set("3");
    for (const char* text : {"abc", "2,5", ""}) {
        const u32 before = test_sensitivity.modified_count();
        test_sensitivity.set(text);
        CHECK(test_sensitivity.f() == 3.0f);
        CHECK(test_sensitivity.modified_count() == before);
    }
    test_sensitivity.set("on");
    CHECK(test_sensitivity.f() == 1.0f);
    test_sensitivity.reset();
    CHECK(test_sensitivity.f() == 2.0f);
}

TEST_CASE("cvar change callbacks and modification counts") {
    static int changes = 0;
    test_name.set_on_change([](Cvar&) { ++changes; });
    const u32 before = test_name.modified_count();
    test_name.set("Merlin");
    test_name.set("Merlin");  // unchanged: no callback
    test_name.set("Morgana");
    CHECK(changes == 2);
    CHECK(test_name.modified_count() == before + 2);
    test_name.set_on_change(nullptr);
    test_name.reset();
}

TEST_CASE("a cvar set to its default counts as set until it is reset") {
    test_gravity.reset();
    CHECK_FALSE(test_gravity.is_set());
    const u32 before = test_gravity.modified_count();
    test_gravity.set("800");
    CHECK(test_gravity.is_set());
    CHECK(test_gravity.is_default());
    CHECK(test_gravity.modified_count() == before);  // the value did not change
    test_gravity.reset();
    CHECK_FALSE(test_gravity.is_set());
    test_gravity.set_f(800.0f);
    CHECK(test_gravity.is_set());
    test_gravity.reset();
    test_gravity.set_i(800);
    CHECK(test_gravity.is_set());
    test_gravity.reset();
}

TEST_CASE("cvar_set enforces READONLY, CHEAT, REPLICATED and Server rules") {
    grim_test::LogCapture log;
    CHECK_FALSE(cvar_set("test_readonly", "2", CvarSource::Console));
    CHECK(test_readonly.f() == 1.0f);
    CHECK(log.contains("read-only"));
    CHECK(cvar_set("test_readonly", "2", CvarSource::Code));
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

    // The server may only set replicated cvars; while connected, local sources cannot change those.
    CHECK(cvar_set("test_gravity", "600", CvarSource::Server));
    CHECK_FALSE(cvar_set("test_name", "Hacked", CvarSource::Server));
    CHECK(std::string(test_name.str()) == "Player");
    cvar_set_replicated_locked(true);
    CHECK_FALSE(cvar_set("test_gravity", "100", CvarSource::Console));
    CHECK(test_gravity.f() == 600.0f);
    CHECK(cvar_set("test_gravity", "700", CvarSource::Server));
    cvar_set_replicated_locked(false);
    CHECK(cvar_set("test_gravity", "800", CvarSource::Console));
}

TEST_CASE("unknown cvars become user cvars from console and config only") {
    grim_test::LogCapture log;
    CHECK_FALSE(cvar_set("test_user_var", "5", CvarSource::Server));
    CHECK_FALSE(cvar_set("test_user_var", "5", CvarSource::Code));
    CHECK(cvar_find("test_user_var") == nullptr);
    CHECK(cvar_set("test_user_var", "5", CvarSource::Console));
    Cvar* user = cvar_find("test_user_var");
    REQUIRE(user != nullptr);
    CHECK(user->has_flag(CVAR_USER_CREATED));
    CHECK(cvar_set("TEST_USER_VAR", "6", CvarSource::Config));
    CHECK(user->i() == 6);
    CHECK(cvar_create_user("bad name", "1") == nullptr);
    CHECK(cvar_create_user("echo", "1") == nullptr);  // command name
    CHECK_FALSE(cvar_is_valid_name("9lives"));
    CHECK(cvar_is_valid_name("+jump"));
    CHECK(cvar_is_valid_name("r_dlights_max"));

    // The pool (256 slots) is reusable after destroying them; engine cvars stay.
    for (int i = 0; i < 400; ++i) {
        if (i % 200 == 0) cvar_destroy_user_cvars();
        REQUIRE(cvar_create_user("test_pool_" + std::to_string(i), "1") != nullptr);
    }
    cvar_destroy_user_cvars();
    CHECK(cvar_find("test_pool_399") == nullptr);
    CHECK(cvar_find("developer") != nullptr);
}

TEST_CASE("cvar_write_archive writes changed ARCHIVE cvars sorted") {
    test_name.set("Say \"hi\"");
    test_sensitivity.set("3.5");
    REQUIRE(cvar_create_user("test_archived_user", "abc", CVAR_ARCHIVE));
    CHECK(archived("seta test_name \"Say 'hi'\"\n"));
    CHECK(archived("seta test_sensitivity \"3.5\"\n"));
    CHECK(archived("seta test_archived_user \"abc\"\n"));
    CHECK_FALSE(archived("test_preset"));   // default value
    CHECK_FALSE(archived("test_gravity"));  // not ARCHIVE
    CHECK(archive().find("test_name") < archive().find("test_sensitivity"));
    test_name.reset();
    cvar_destroy_user_cvars();

    // Compared with the baseline a defaults config set, not with the registered defaults.
    cvar_set_archive_baseline(true);
    CHECK_FALSE(archived("test_sensitivity"));
    test_sensitivity.reset();  // the user chose the registered default: it must be saved
    CHECK(archived("seta test_sensitivity \"2.0\"\n"));
    cvar_set_archive_baseline(false);
    CHECK_FALSE(archived("test_sensitivity"));
}
