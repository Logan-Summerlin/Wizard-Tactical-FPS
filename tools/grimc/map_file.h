// .map source files: parser and writer (Quake standard and Valve 220).
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "tools/grimc/grimc_common.h"

namespace grimc {

enum class MapFormat { Quake, Valve220 };

struct MapFace {
    DVec3 points[3];
    std::string point_text[3];  // original "x y z" text of each point
    std::string texture;        // as written in the file
    std::string tail;           // text after the texture name (axes, offsets, rotation, scale, extras)
    bool valve = false;         // Valve 220 texture axes
    int line = 0;

    // Outward plane through the three points (not snapped); zero normal if
    // the points are collinear.
    DPlane plane() const;
};

struct MapBrush {
    std::vector<MapFace> faces;
    int line = 0;
};

struct MapEntity {
    std::vector<std::pair<std::string, std::string>> keys;  // file order, duplicates kept
    std::vector<MapBrush> brushes;
    int line = 0;

    // Last value of `key`, or `fallback` when missing.
    std::string get(std::string_view key, std::string_view fallback = {}) const;
    bool has(std::string_view key) const;
    // Replaces the first occurrence (dropping later duplicates) or appends.
    void set(std::string_view key, std::string_view value);
    void remove(std::string_view key);
    std::string classname() const { return get("classname"); }
};

struct MapFile {
    std::vector<MapEntity> entities;
    MapFormat format = MapFormat::Quake;
    std::string source_name;
};

// Throws Error with "<source>:<line>: <what>" on malformed input.
MapFile parse_map(std::string_view text, const std::string& source_name);
MapFile load_map(const fs::path& path);
// Serialises back to .map text (Valve 220 header when the format is Valve).
std::string write_map(const MapFile& map, std::string_view comment = {});

}  // namespace grimc
