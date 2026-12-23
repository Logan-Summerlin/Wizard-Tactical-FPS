// Helpers shared by the grimc tests: the fixture map tests/data/maps/test_room.{map,bsp,lit} (written by
// make_test_room.py), the shipped materials and point entities.
#pragma once

#include <string>

#include "test_support.h"
#include "tools/grimc/map_file.h"
#include "tools/grimc/materials.h"

namespace grimc_test {

inline grimc::MapFile test_room() { return grimc::load_map(grim_test::data_path("maps/test_room.map")); }

inline grimc::MaterialDb shipped_materials() {
    grimc::MaterialDb db;
    db.load(grim_test::source_path("content/defs/materials.gdf"));
    return db;
}

inline grimc::MapEntity point_entity(const char* classname, const char* origin) {
    grimc::MapEntity e;
    e.set("classname", classname);
    e.set("origin", origin);
    return e;
}

}  // namespace grimc_test
