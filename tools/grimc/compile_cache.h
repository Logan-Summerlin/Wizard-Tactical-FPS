// `grimc bridge --reuse`: which steps of the last compile in the same work directory still hold.
//
// qbsp and vis read the brushes; light reads the brushes and the lights; the rest of a map (spawns,
// items, bot hints, sounds) only goes into the entity text of the .gbsp, which the conversion takes
// from the source map. So after a compile the bridge writes a record of what each step read:
//
//   nothing changed for any step      convert the finished .bsp again
//   only lights changed               new entity text (qbsp -onlyents), light, convert
//   a brush changed                   everything
//
// A point entity at a new place must not hide a leak: when its origin is in a solid leaf of the kept
// .bsp (a wall, or the void outside), everything is compiled. The result is the same file as a full
// compile's (tests/unit/grimc/compile_cache_test.cpp; the tools are deterministic).
#pragma once

#include "tools/grimc/bsp2.h"
#include "tools/grimc/map_file.h"

namespace grimc {

enum class ReusableSteps { None, QbspAndVis, All };

// What decides the output of the external tools, besides the map and the texture sizes.
struct ToolSetup {
    fs::path ericw_dir;  // the tools' own files count too: an update compiles again
    bool fast = false;
    bool write_lit = false;
};

struct CompileRecord {
    u64 geometry = 0;            // brushes, brush entities, texture sizes, tools, options
    u64 light = 0;               // the lights, what they aim at, worldspawn's lighting keys
    std::vector<DVec3> origins;  // of the point entities
};

// `map` is the translated map the tools read (bridge_translate.h).
CompileRecord make_compile_record(const MapFile& map, const std::vector<u8>& wad, const ToolSetup& setup);

// `kept` is the finished .bsp of the compile that `last` describes.
ReusableSteps reusable_steps(const CompileRecord& last, const CompileRecord& now, const Bsp2File& kept);

// The record's file: "geometry <hex>", "light <hex>" and one "origin <x> <y> <z>" per line.
std::string write_compile_record(const CompileRecord& record);
bool parse_compile_record(std::string_view text, CompileRecord* out);

}  // namespace grimc
