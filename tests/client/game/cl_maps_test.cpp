// The shipped-map list of Play Offline (game/client/cl_maps.h): maps.gdf's loader, the maps the
// menu offers (those compiled), the remembered choice, Random and the fallback.
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "doctest.h"

#include "game/client/cl_maps.h"

namespace {

using namespace game;

bool exists_in(std::string_view name, void* user) {
    return static_cast<const std::set<std::string>*>(user)->count(std::string(name)) != 0;
}

}  // namespace

TEST_CASE("maps: the shipped maps.gdf lists the five pre-alpha maps with a title, a line and a sky") {
    std::ifstream in("content/defs/maps.gdf", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    MapList list;
    REQUIRE(list.parse(ss.str(), "maps.gdf").ok());
    REQUIRE(list.count() == 5);
    CHECK(list.at(0).name.view() == "ashford_keep");
    CHECK(list.find("frostmere_harbor") == 4);
    for (u32 i = 0; i < list.count(); ++i) {
        CHECK(!list.at(i).title.empty());
        CHECK(!list.at(i).description.empty());
        CHECK(list.at(i).description.size() <= 56);  // one row of the Play Offline panel
        CHECK(!list.at(i).sky.empty());
    }
    CHECK(list.at(0).sky.view() == "textures/sky/sky_gold");
}

TEST_CASE("maps: the menu offers the compiled maps in file order and remembers the choice") {
    MapList list;
    REQUIRE(list.parse("map a { title \"A\" }\nmap b { title \"B\" }\nfoo bar { }\nmap c { title \"C\" }\n", "t").ok());
    CHECK(list.count() == 3);
    CHECK(list.find("bar") == -1);
    std::set<std::string> built = {"a", "c"};
    u8 avail[kMaxMapInfos];
    const u32 n = maps_available(list, &exists_in, &built, avail);
    REQUIRE(n == 2);
    CHECK(avail[0] == 0);
    CHECK(avail[1] == 2);
    CHECK(map_choice(list, avail, n, "c", "a") == 1);
    CHECK(map_choice(list, avail, n, "b", "c") == 1);  // b is not built: the fallback
    CHECK(map_choice(list, avail, n, "", "a") == 0);
    CHECK(map_choice(list, avail, n, "zzz", "zzz") == 0);
    CHECK(map_choice(list, avail, n, kMapRandom, "a") == n);  // the Random entry
    std::set<std::string> none;
    CHECK(maps_available(list, &exists_in, &none, avail) == 0);
    CHECK(map_choice(list, avail, 0, kMapRandom, "a") == 0);
}
