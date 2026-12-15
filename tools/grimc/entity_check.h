// Map entities against the entity schema (engine/core/entity_schema.h,
// docs/design/entity-schema.md): `grimc entities` and `grimc validate
// --schema`.
//
//   grimc entities --schema content/defs/entities.gdf content/maps/*.map [--werror]
//
// Accepts .map sources and compiled .gbsp files. Prints one line per finding,
//   <path>:<line>: error: <classname>: <key>: <message>
// (".gbsp" findings name the entity index instead of a line) and a summary
// per file. Exit status 1 when any file has an error, or a warning with
// --werror.
#pragma once

#include <string>
#include <vector>

#include "engine/core/entity_schema.h"
#include "tools/grimc/map_file.h"

namespace grim {
class EntityList;
}

namespace grimc {

// The entities of a parsed .map file as an EntitySource (line numbers kept).
class MapEntitySource final : public grim::EntitySource {
public:
    explicit MapEntitySource(const MapFile& map) : map_(map) {}
    grim::u32 entity_count() const override { return static_cast<grim::u32>(map_.entities.size()); }
    grim::u32 pair_count(grim::u32 e) const override { return static_cast<grim::u32>(map_.entities[e].keys.size()); }
    std::string_view key(grim::u32 e, grim::u32 p) const override { return map_.entities[e].keys[p].first; }
    std::string_view value(grim::u32 e, grim::u32 p) const override { return map_.entities[e].keys[p].second; }
    grim::u32 line(grim::u32 e) const override { return static_cast<grim::u32>(map_.entities[e].line); }

private:
    const MapFile& map_;
};

struct EntityCheckResult {
    grim::SchemaValidation counts;
    std::vector<std::string> lines;  // formatted findings, in entity order
};

// Validates `source` and formats each finding with `path`.
EntityCheckResult check_entities(const grim::EntitySchema& schema, const grim::EntitySource& source,
                                 const std::string& path);

// Loads a schema file; throws Error with the parse message.
void load_entity_schema(const fs::path& path, grim::EntitySchema& schema);

// `grimc entities`: returns the exit code.
int cmd_entities(const std::vector<std::string>& paths, const fs::path& schema_path, bool werror);

}  // namespace grimc
