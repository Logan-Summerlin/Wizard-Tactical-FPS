// Regression tests for engine/bsp defects found by the fuzz targets in
// tests/fuzz (inputs in tests/fuzz/regressions/).
#include <doctest.h>

#include <string_view>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"

using namespace grim;

// fuzz_replay_entities (portable driver, GCC UBSan): EntityList::parse of an
// empty view holding nullptr called memcpy(dst, nullptr, 0) (UB,
// nonnull-attribute). An unloaded map's entities_text() is such a view.
TEST_CASE("fuzz regression: EntityList parses an empty null view") {
    EntityList ents;
    CHECK(ents.parse(std::string_view()));
    CHECK(ents.count() == 0);
    BspMap unloaded;
    CHECK(unloaded.entities_text().empty());
    CHECK(ents.parse(unloaded.entities_text()));
    CHECK(ents.empty());
}
