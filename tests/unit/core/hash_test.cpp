// Tests for engine/core/hash.h and name_index.h.
#include <doctest.h>

#include <map>
#include <string>

#include "engine/core/hash.h"
#include "engine/core/name_index.h"
#include "engine/core/rng.h"

using namespace grim;

TEST_CASE("hash_bytes is xxHash64, fnv1a64 is FNV-1a") {
    // Reference values of XXH64 (seed 0) from the xxHash specification.
    CHECK(hash_bytes("", 0) == 0xEF46DB3751D8E999ull);
    CHECK(hash_string("abc") == 0x44BC2CF5AD770999ull);
    Hasher64 h;
    h.update("ab", 2);
    h.update("c");
    CHECK(h.digest() == hash_string("abc"));
    h.reset(7);
    h.update("abc");
    CHECK(h.digest() == hash_string("abc", 7));
    CHECK(h.digest() != hash_string("abc"));
    static_assert(fnv1a64("") == 0xcbf29ce484222325ull);
    CHECK(fnv1a64("foobar") == 0x85944171f73967e8ull);
    CHECK(hash_combine(1, 2) != hash_combine(2, 1));
}

TEST_CASE("normalize_path canonical form") {
    const struct {
        const char* path;
        const char* normalized;  // "" = refused
    } cases[] = {{"Textures\\GB_Floor.GTEX", "textures/gb_floor.gtex"},
                 {"./maps//gb_sandbox.gbsp", "maps/gb_sandbox.gbsp"},
                 {"/sounds/./storm/cast.wav/", "sounds/storm/cast.wav"},
                 {"././a", "a"},
                 {".hidden/x..y", ".hidden/x..y"},  // dots inside names are fine
                 {"../secret.cfg", ""},
                 {"maps/../../etc/passwd", ""},
                 {"C:/windows/system.ini", ""},
                 {"bad\x01name", ""},
                 {"", ""},
                 {"./", ""}};
    for (const auto& c : cases) {
        CAPTURE(c.path);
        char out[64];
        CHECK(normalize_path(c.path, out, sizeof(out)) == (c.normalized[0] != '\0'));
        CHECK(std::string(out) == c.normalized);
    }
    char tiny[6];
    CHECK_FALSE(normalize_path("abcdef", tiny, sizeof(tiny)));  // does not fit
    CHECK(normalize_path("abcde", tiny, sizeof(tiny)));
}

TEST_CASE("NameIndex matches a map while its probe runs collide, wrap and shift") {
    struct Named {
        std::string text;
        std::string_view name() const { return text; }
    };
    Named objects[30];
    for (int i = 0; i < 30; ++i) objects[i].text = "Name" + std::to_string(i);
    detail::NameIndex<Named, 16> index{};
    std::map<std::string, Named*> model;
    Rng rng(11);
    for (int step = 0; step < 5000; ++step) {
        CAPTURE(step);
        Named& o = objects[rng.next_below(30)];
        // Few home slots, so that most entries collide.
        const auto hash = [](const Named& n) { return detail::name_hash(n.text) % 4 + 13; };
        if (model.contains(o.text)) {
            CHECK(index.remove(&o, hash(o)));
            model.erase(o.text);
        } else if (index.insert(&o, hash(o))) {
            model[o.text] = &o;
        } else {
            CHECK(model.size() == 15);  // one slot stays free
        }
        CHECK(index.count == model.size());
        for (const Named& n : objects) {
            const auto it = model.find(n.text);
            REQUIRE(index.find(n.text, hash(n)) == (it == model.end() ? nullptr : it->second));
        }
    }
}
