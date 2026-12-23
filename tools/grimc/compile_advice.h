// What to do about the compile failures a mapper meets most: which entity, brush and texture is at
// fault, where, and how to fix it. The external tools give a position at best, and light finds a
// light inside a wall only after qbsp and vis have run.
//
//   for (const std::string& e : advice.lights_in_solid(map)) ...   before the tools run
//   advice.explain(warnings)                                       their warnings, explained
//   advice.explain_leak(qbsp_output, pointfile_text)
#pragma once

#include <string>
#include <vector>

#include "tools/grimc/map_brushes.h"

namespace grimc {

class CompileAdvice {
public:
    // `map` is the source map; it must outlive the object.
    CompileAdvice(const MapFile& map, const MaterialDb& materials);

    // One line per light that stands too deep in a brush for the light tool to move it out.
    std::vector<std::string> lights_in_solid() const;

    // The warnings with the brush, the lights and the fix; the same trouble on one brush counts once.
    std::vector<std::string> explain(const std::vector<std::string>& warnings) const;

    // Which entity sees the void, and where the way out of the map leaves its bounds. `pointfile` is
    // the text of the .pts file ("x y z" per line).
    std::string explain_leak(const std::string& qbsp_output, const std::string& pointfile) const;

    // "brush (0 0 -16)-(64 64 0) gb_floor of func_detail, line 12"; empty when none is within `reach`.
    std::string brush_at(DVec3 p, double reach) const;

private:
    std::string explain_one(const std::string& warning) const;
    std::string light_styles_near(DVec3 p) const;

    const MapFile& map_;
    CollisionBuild collision_;
};

}  // namespace grimc
