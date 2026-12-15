// `grimc entities`: checks the entities of map sources against the entity schema (see entity_check.h).
#include "tools/grimc/entity_check.h"

#include <cstdio>
#include <string_view>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/bsp/entity_list_source.h"

namespace grimc {

namespace {

struct Collect {
    const std::string* path;
    std::vector<std::string>* lines;
};

void collect(const grim::SchemaDiagnostic& d, void* user) {
    const Collect& c = *static_cast<const Collect*>(user);
    std::string s = *c.path;
    if (d.line) {
        s += ":" + std::to_string(d.line);
    } else {
        s += ": entity " + std::to_string(d.entity);
    }
    s += d.severity == grim::SchemaSeverity::Error ? ": error: " : ": warning: ";
    s += d.classname.empty() ? std::string("(no classname)") : std::string(d.classname);
    if (!d.key.empty()) s += ": " + std::string(d.key);
    s += ": ";
    s += d.message;
    c.lines->push_back(std::move(s));
}

bool ends_with(const std::string& s, std::string_view suffix) {
    return s.size() >= suffix.size() && std::string_view(s).substr(s.size() - suffix.size()) == suffix;
}

}  // namespace

EntityCheckResult check_entities(const grim::EntitySchema& schema, const grim::EntitySource& source,
                                 const std::string& path) {
    EntityCheckResult r;
    Collect c{&path, &r.lines};
    r.counts = grim::entity_schema_validate(schema, source, &collect, &c);
    return r;
}

void load_entity_schema(const fs::path& path, grim::EntitySchema& schema) {
    const std::vector<u8> bytes = read_file(path);
    const std::string text(bytes.begin(), bytes.end());
    const std::string name = path.generic_string();
    if (grim::Status st = schema.parse(text, name.c_str()); !st) fail("%s", st.error().message);
}

int cmd_entities(const std::vector<std::string>& paths, const fs::path& schema_path, bool werror) {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_entity_schema(schema_path, schema);
    bool failed = false;
    for (const std::string& path : paths) {
        EntityCheckResult r;
        size_t entities = 0;
        if (ends_with(path, ".gbsp")) {
            const std::vector<u8> bytes = read_file(path);
            grim::BspMap map;
            if (grim::Status st = map.load(std::span<const u8>(bytes.data(), bytes.size())); !st) {
                std::printf("%s: error: %s\n", path.c_str(), st.error().message);
                failed = true;
                continue;
            }
            grim::EntityList list;
            if (grim::Status st = list.parse(map.entities_text(), grim::MemTag::Temp); !st) {
                std::printf("%s: error: %s\n", path.c_str(), st.error().message);
                failed = true;
                continue;
            }
            entities = list.count();
            r = check_entities(schema, grim::EntityListSource(list), path);
        } else {
            const MapFile map = load_map(path);
            entities = map.entities.size();
            r = check_entities(schema, MapEntitySource(map), path);
        }
        for (const std::string& line : r.lines) std::printf("%s\n", line.c_str());
        const bool bad = !r.counts.ok() || (werror && r.counts.warnings > 0);
        std::printf("%s: %s (%zu entities, %u error(s), %u warning(s))\n", path.c_str(), bad ? "FAIL" : "OK", entities,
                    r.counts.errors, r.counts.warnings);
        failed = failed || bad;
    }
    return failed ? 1 : 0;
}

}  // namespace grimc
