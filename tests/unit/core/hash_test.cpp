// Tests for engine/core/hash.h and string_id.h.
#include <doctest.h>

#include <cstring>
#include <string>

#include "core_test_util.h"
#include "engine/core/hash.h"
#include "engine/core/string_id.h"

using namespace grim;

TEST_CASE("hash_bytes is xxHash64") {
    // Reference values of XXH64 (seed 0) from the xxHash specification.
    CHECK(hash_bytes("", 0) == 0xEF46DB3751D8E999ull);
    CHECK(hash_string("abc") == 0x44BC2CF5AD770999ull);
    CHECK(hash_string("abc", 1) != hash_string("abc"));
    CHECK(hash_string("abc") == hash_bytes("abc", 3));

    Hasher64 h;
    h.update("ab", 2);
    h.update("c");
    CHECK(h.digest() == hash_string("abc"));
    h.reset(7);
    h.update("abc");
    CHECK(h.digest() == hash_string("abc", 7));
}

TEST_CASE("normalize_path canonical form") {
    char out[64];
    CHECK(normalize_path("Textures\\GB_Floor.GTEX", out, sizeof(out)));
    CHECK(std::string(out) == "textures/gb_floor.gtex");
    CHECK(normalize_path("./maps//gb_sandbox.gbsp", out, sizeof(out)));
    CHECK(std::string(out) == "maps/gb_sandbox.gbsp");
    CHECK(normalize_path("/sounds/./storm/cast.wav/", out, sizeof(out)));
    CHECK(std::string(out) == "sounds/storm/cast.wav");
    CHECK(normalize_path("././a", out, sizeof(out)));
    CHECK(std::string(out) == "a");
    CHECK(normalize_path(".hidden/x..y", out, sizeof(out)));  // dots inside names are fine
    CHECK(std::string(out) == ".hidden/x..y");

    CHECK_FALSE(normalize_path("../secret.cfg", out, sizeof(out)));
    CHECK(out[0] == '\0');
    CHECK_FALSE(normalize_path("maps/../../etc/passwd", out, sizeof(out)));
    CHECK_FALSE(normalize_path("C:/windows/system.ini", out, sizeof(out)));
    CHECK_FALSE(normalize_path("bad\x01name", out, sizeof(out)));
    CHECK_FALSE(normalize_path("", out, sizeof(out)));
    CHECK_FALSE(normalize_path("./", out, sizeof(out)));
    char tiny[6];
    CHECK_FALSE(normalize_path("abcdef", tiny, sizeof(tiny)));  // does not fit
    CHECK(normalize_path("abcde", tiny, sizeof(tiny)));
}

TEST_CASE("hash_path equals hash_bytes of the normalised path") {
    char out[64];
    REQUIRE(normalize_path("Textures\\GB_Floor.gtex", out, sizeof(out)));
    CHECK(hash_path("Textures\\GB_Floor.gtex") == hash_bytes(out, std::strlen(out)));
    CHECK(hash_path("textures/gb_floor.gtex") == hash_path("./TEXTURES//gb_floor.GTEX"));
    CHECK(hash_path("../x") == 0u);
}

TEST_CASE("fnv1a64 and hash mixing") {
    static_assert(fnv1a64("") == 0xcbf29ce484222325ull);
    static_assert(fnv1a64("a") == 0xaf63dc4c8601ec8cull);
    CHECK(fnv1a64("foobar") == 0x85944171f73967e8ull);
    CHECK(hash_mix64(1) != hash_mix64(2));
    CHECK(hash_combine(1, 2) != hash_combine(2, 1));
    CHECK(Hash<u32>{}(5) == hash_mix64(5));
}

TEST_CASE("StringId literals, registry and collisions") {
    constexpr StringId kFire = "fireball"_sid;
    static_assert(kFire.value == fnv1a64("fireball"));
    CHECK(make_string_id("fireball") == kFire);
    CHECK_FALSE(StringId{}.is_valid());
    CHECK(kFire.is_valid());

    const StringId runtime = string_id("frostshard");
    CHECK(runtime == "frostshard"_sid);
    CHECK(std::string(string_id_name(runtime)) == "frostshard");
    CHECK(std::string(string_id_name(StringId{})) == "");
    CHECK(std::string(string_id_name("never_registered_name"_sid)) == "<unregistered>");
    string_id_register("thunder_rune");
    CHECK(std::string(string_id_name("thunder_rune"_sid)) == "thunder_rune");

    switch (runtime.value) {
        case "frostshard"_sid.value: CHECK(true); break;
        default: CHECK(false); break;
    }
}
